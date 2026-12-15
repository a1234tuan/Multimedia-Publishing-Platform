package com.ruoyi.media.service;

import java.io.IOException;
import java.nio.file.Path;
import java.util.List;
import java.util.concurrent.TimeUnit;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Component;
import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.ruoyi.common.exception.ServiceException;

@Component
public class Mp4Probe
{
    private static final Logger log = LoggerFactory.getLogger(Mp4Probe.class);

    private final String executable;
    private final ObjectMapper json;

    public Mp4Probe(@Value("${media.ffprobe.executable:ffprobe}") String executable, ObjectMapper json)
    {
        this.executable = executable;
        this.json = json;
    }

    public void validate(Path file)
    {
        List<String> command = List.of(executable, "-v", "error", "-protocol_whitelist", "file",
            "-f", "mov", "-enable_drefs", "0", "-select_streams", "V:0",
            "-show_entries", "stream=width,height:format_tags=major_brand", "-of", "json", "-i", file.toString());
        Process process;
        try
        {
            process = new ProcessBuilder(command).redirectError(ProcessBuilder.Redirect.DISCARD).start();
        }
        catch (IOException e)
        {
            log.error("无法启动视频检查程序 ffprobe", e);
            throw new ServiceException("服务端视频检查暂不可用，请检查 ffprobe 配置");
        }

        try (var output = process.getInputStream())
        {
            if (!process.waitFor(10, TimeUnit.SECONDS) || process.exitValue() != 0)
            {
                throw invalidVideo();
            }
            JsonNode result = json.readTree(output.readNBytes(4096));
            JsonNode stream = result.path("streams").path(0);
            String brand = result.path("format").path("tags").path("major_brand").asText().strip();
            if (brand.isEmpty() || brand.equals("qt") || stream.path("width").asInt() < 1
                    || stream.path("height").asInt() < 1)
            {
                throw invalidVideo();
            }
        }
        catch (IOException e)
        {
            throw invalidVideo();
        }
        catch (InterruptedException e)
        {
            Thread.currentThread().interrupt();
            throw new ServiceException("视频检查已中断，请重试");
        }
        finally
        {
            if (process.isAlive())
            {
                process.destroyForcibly();
            }
        }
    }

    private static ServiceException invalidVideo()
    {
        return new ServiceException("无法读取 MP4 视频轨道，请检查文件是否完整", 400);
    }
}
