package com.ruoyi.iot;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;
import jakarta.annotation.PreDestroy;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.stereotype.Component;
import com.ruoyi.media.domain.Publication;
import com.ruoyi.media.mapper.PublicationMapper;
import com.ruoyi.media.service.LiveAccessService;
import com.ruoyi.media.service.TemperatureMonitor;

/** Browser-only, on-demand thumbnail feed. Qt keeps its independent full-rate RTSP connection. */
@Component
@ConditionalOnProperty(name = "media.iot.enabled", havingValue = "true")
public class AlarmPreview
{
    private final TemperatureMonitor monitor;
    private final PublicationMapper publications;
    private final LiveAccessService access;
    private final ScheduledExecutorService watchdog = Executors.newSingleThreadScheduledExecutor();
    private Process reader;
    private long alarm, requested, started, lastFrame;
    private byte[] image;

    public AlarmPreview(TemperatureMonitor monitor, PublicationMapper publications, LiveAccessService access)
    {
        this.monitor = monitor;
        this.publications = publications;
        this.access = access;
        watchdog.scheduleWithFixedDelay(this::check, 500, 500, TimeUnit.MILLISECONDS);
    }

    public synchronized byte[] current(long event)
    {
        long now = System.currentTimeMillis();
        TemperatureMonitor.Snapshot state = monitor.snapshot();
        if (!state.active() || event != state.triggeredAt()) return null;
        requested = now;
        if (alarm != event)
        {
            close();
            alarm = event;
            started = 0;
        }
        if (reader == null && now - started > 3000)
        {
            Publication row = publications.selectAlarm(TemperatureMonitor.DEVICE);
            if (row == null || !state.target().equals(row.targetTerminalId())) return null;
            String ticket = access.issue(row, state.target());
            started = now;
            try
            {
                Process p = new ProcessBuilder("ffmpeg", "-nostdin", "-loglevel", "error",
                    "-rtsp_transport", "tcp", "-timeout", "5000000", "-i",
                    "rtsp://127.0.0.1:8554/live/phone?ticket=" + ticket,
                    "-an", "-vf", "fps=3,scale=640:-2", "-c:v", "mjpeg", "-q:v", "5", "-f", "image2pipe", "-")
                    .redirectError(ProcessBuilder.Redirect.DISCARD).start();
                reader = p;
                Thread worker = new Thread(() -> capture(p), "alarm-preview");
                worker.setDaemon(true);
                worker.start();
            }
            catch (IOException ignored) { return null; }
        }
        return now - lastFrame < 2000 ? image : null;
    }

    private void capture(Process process)
    {
        try (var input = new java.io.BufferedInputStream(process.getInputStream()))
        {
            ByteArrayOutputStream jpeg = new ByteArrayOutputStream();
            int previous = 0;
            for (int b; (b = input.read()) >= 0; previous = b)
            {
                jpeg.write(b);
                if (jpeg.size() > 1024 * 1024) break;
                if (previous == 0xff && b == 0xd9)
                {
                    synchronized (this)
                    {
                        if (reader != process) return;
                        image = jpeg.toByteArray();
                        lastFrame = System.currentTimeMillis();
                    }
                    jpeg.reset();
                }
            }
        }
        catch (IOException ignored) { /* Stream ended or was withdrawn. */ }
        finally
        {
            synchronized (this) { if (reader == process) close(); }
        }
    }

    private synchronized void check()
    {
        if (reader == null) return;
        long now = System.currentTimeMillis();
        if (now - requested > 2500 || monitor.snapshot().triggeredAt() != alarm
            || now - Math.max(started, lastFrame) > 8000) close();
    }

    private synchronized void close()
    {
        if (reader != null) reader.destroyForcibly();
        reader = null;
        image = null;
        lastFrame = 0;
    }

    @PreDestroy
    public void stop()
    {
        watchdog.shutdownNow();
        close();
    }
}
