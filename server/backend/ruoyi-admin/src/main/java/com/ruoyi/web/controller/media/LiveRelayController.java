package com.ruoyi.web.controller.media;

import java.io.IOException;
import jakarta.servlet.http.HttpServletRequest;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RestController;
import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.ruoyi.common.annotation.Anonymous;
import com.ruoyi.media.service.LiveAccessService;

@RestController
public class LiveRelayController
{
    private static final Logger log = LoggerFactory.getLogger(LiveRelayController.class);

    private final LiveAccessService access;
    private final ObjectMapper json;

    public LiveRelayController(LiveAccessService access, ObjectMapper json)
    {
        this.access = access;
        this.json = json;
    }

    // MediaMTX only inspects the HTTP status. Never return a RuoYi business error with HTTP 200.
    @Anonymous
    @PostMapping("/api/display/live/authorize")
    public ResponseEntity<Void> authorize(HttpServletRequest request)
    {
        try
        {
            if ("127.0.0.1".equals(request.getRemoteAddr()) && allowed(request))
            {
                return ResponseEntity.noContent().build();
            }
        }
        catch (IOException | RuntimeException ex)
        {
            log.warn("直播授权失败，拒绝本次连接 ({})", ex.getClass().getSimpleName());
        }
        return ResponseEntity.status(403).build();
    }

    private boolean allowed(HttpServletRequest request) throws IOException
    {
        JsonNode data = json.readTree(request.getInputStream());
        if (!"live/phone".equals(data.path("path").asText()))
        {
            return false;
        }
        String action = data.path("action").asText();
        String ip = data.path("ip").asText();
        String protocol = data.path("protocol").asText();
        if ("publish".equals(action) && "rtmp".equals(protocol))
        {
            // The relay launcher fixes these two addresses in its local callback URL.
            return !ip.isBlank() && (ip.equals(request.getParameter("phone")) || ip.equals(request.getParameter("pc")));
        }
        return "read".equals(action) && "rtsp".equals(protocol) && "127.0.0.1".equals(ip)
            && access.canRead(data.path("query").asText());
    }
}
