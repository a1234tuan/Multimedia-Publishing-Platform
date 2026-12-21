package com.ruoyi.media.service;

import java.util.ArrayDeque;
import java.util.List;
import java.util.Map;
import java.util.UUID;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.stereotype.Service;
import org.springframework.transaction.support.TransactionTemplate;
import jakarta.annotation.PostConstruct;
import com.ruoyi.common.exception.ServiceException;

/** One simulated sensor. A command only changes the publisher; only received telemetry can raise an alarm. */
@Service
@ConditionalOnProperty(name = "media.iot.enabled", havingValue = "true")
public class TemperatureMonitor
{
    public static final String DEVICE = "TEMP-001";
    public static final String TITLE = "高温告警 · 1号机房";
    private static final double HIGH = 50, LOW = 45;
    private static final long STALE = 8000;
    private final TerminalService terminals;
    private final JdbcTemplate db;
    private final TransactionTemplate tx;
    private final ArrayDeque<Reading> samples = new ArrayDeque<>();
    private String run;
    private String target;
    private double setting = 26;
    private boolean active;
    private long lastSample;
    private long lastMessage;
    private long triggeredAt;

    public TemperatureMonitor(TerminalService terminals, JdbcTemplate db, TransactionTemplate tx)
    {
        this.terminals = terminals;
        this.db = db;
        this.tx = tx;
    }

    @PostConstruct
    void onRestart()
    {
        // A stopped simulator must never leave a camera published by an earlier process.
        clear("restart");
    }

    public synchronized void control(boolean running, String terminalId, double value)
    {
        if (!running)
        {
            if (active) clear("stop");
            run = null;
            return;
        }
        String id = TerminalService.normalizeOptionalTerminalId(terminalId);
        if (id == null || !terminals.exists(id))
            throw new ServiceException("请指定已登记的终端，告警不能广播", 400);
        if (run != null && !id.equals(target))
            throw new ServiceException("更换目标前请先停止模拟", 409);
        if (!Double.isFinite(value) || value < 0 || value > 100)
            throw new ServiceException("温度范围为 0 到 100 ℃", 400);
        if (run == null)
        {
            lastSample = lastMessage = 0;
            target = id;
            samples.clear();
        }
        setting = Math.round(value * 10) / 10.0;
        // A late message from a previous setting must not undo a newer command.
        run = UUID.randomUUID().toString();
    }

    public synchronized Telemetry nextMessage()
    {
        return run == null ? null : new Telemetry(DEVICE, run, System.currentTimeMillis(), setting);
    }

    public synchronized void accept(Telemetry msg)
    {
        long now = System.currentTimeMillis();
        if (run == null || msg == null || !run.equals(msg.runId()) || !DEVICE.equals(msg.deviceId())
            || msg.sentAt() <= lastMessage || msg.sentAt() < now - STALE || msg.sentAt() > now + 1000
            || msg.temperature() == null || !Double.isFinite(msg.temperature())
            || msg.temperature() < 0 || msg.temperature() > 100) return;

        double temp = msg.temperature();
        if (!active && temp >= HIGH)
        {
            tx.executeWithoutResult(status -> {
                db.update("""
                    INSERT INTO media_alarm (device_id,terminal_id,trigger_temp) VALUES (?,?,?)
                    """, DEVICE, target, temp);
                db.update("""
                    INSERT INTO media_publication
                      (title,type,content,status,target_terminal_id,created_by,auto_source,published_at)
                    VALUES (?,'live',?,'published',?,'iot',?,CURRENT_TIMESTAMP(6))
                    ON DUPLICATE KEY UPDATE content=?, target_terminal_id=?, status='published',
                      published_at=CURRENT_TIMESTAMP(6), updated_at=CURRENT_TIMESTAMP(6), version=version+1
                    """, TITLE, caption(temp), target, DEVICE, caption(temp), target);
            });
            active = true;
            triggeredAt = now;
        }
        else if (active && temp < LOW)
        {
            clear("normal");
        }
        lastMessage = msg.sentAt();
        lastSample = now;
        samples.addLast(new Reading(now, temp));
        while (samples.size() > 120 || samples.getFirst().time() < now - 120000) samples.removeFirst();
    }

    private String caption(double temp)
    {
        return "1号机房 · 触发温度 " + temp + " ℃ · 请核实现场情况";
    }

    public synchronized void expire()
    {
        if (active && System.currentTimeMillis() - lastSample >= STALE) clear("timeout");
    }

    private void clear(String reason)
    {
        tx.executeWithoutResult(status -> {
            db.update("""
                UPDATE media_publication SET status='draft', published_at=NULL,
                    updated_at=CURRENT_TIMESTAMP(6), version=version+1
                WHERE auto_source=? AND type='live' AND status='published'
                """, DEVICE);
            db.update("""
                UPDATE media_alarm SET ended_at=CURRENT_TIMESTAMP(3), end_reason=?
                WHERE open_device=?
                """, reason, DEVICE);
        });
        active = false;
        triggeredAt = 0;
    }

    public synchronized String liveTarget()
    {
        return active ? target : null;
    }

    public synchronized Snapshot snapshot()
    {
        long now = System.currentTimeMillis();
        return new Snapshot(DEVICE, run != null, target, setting, active, triggeredAt, HIGH, LOW,
            run != null && lastSample != 0 && now - lastSample < STALE, lastSample, now, List.copyOf(samples));
    }

    public List<Map<String, Object>> history()
    {
        return db.queryForList("""
            SELECT a.id, a.terminal_id AS terminalId, t.terminal_name AS terminalName, a.trigger_temp AS temperature,
                CAST(UNIX_TIMESTAMP(a.started_at) * 1000 AS UNSIGNED) AS startedAt,
                CAST(UNIX_TIMESTAMP(a.ended_at) * 1000 AS UNSIGNED) AS endedAt, a.end_reason AS reason
            FROM media_alarm a LEFT JOIN media_terminal t ON a.terminal_id=t.terminal_id
            WHERE a.device_id=? ORDER BY a.id DESC LIMIT 30
            """, DEVICE);
    }

    public record Telemetry(String deviceId, String runId, long sentAt, Double temperature) {}
    public record Reading(long time, double value) {}
    public record Snapshot(String deviceId, boolean running, String target, double setting, boolean active,
                           long triggeredAt, double high, double low, boolean fresh, long lastSample,
                           long now, List<Reading> readings) {}
}
