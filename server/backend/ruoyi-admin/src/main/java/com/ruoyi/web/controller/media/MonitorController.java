package com.ruoyi.web.controller.media;

import java.util.List;
import java.util.Map;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.http.CacheControl;
import org.springframework.http.MediaType;
import org.springframework.http.ResponseEntity;
import org.springframework.security.access.prepost.PreAuthorize;
import org.springframework.web.bind.annotation.*;
import jakarta.validation.Valid;
import jakarta.validation.constraints.NotNull;
import com.ruoyi.common.annotation.Log;
import com.ruoyi.common.core.domain.AjaxResult;
import com.ruoyi.common.enums.BusinessType;
import com.ruoyi.iot.AlarmPreview;
import com.ruoyi.iot.TemperatureMqtt;
import com.ruoyi.media.service.TemperatureMonitor;
import com.ruoyi.media.service.TerminalService;

@RestController
@RequestMapping("/media/monitor")
@ConditionalOnProperty(name = "media.iot.enabled", havingValue = "true")
public class MonitorController
{
    private final TemperatureMonitor monitor;
    private final TemperatureMqtt mqtt;
    private final TerminalService terminals;
    private final AlarmPreview preview;

    public MonitorController(TemperatureMonitor monitor, TemperatureMqtt mqtt, TerminalService terminals,
                             AlarmPreview preview)
    {
        this.monitor = monitor;
        this.mqtt = mqtt;
        this.terminals = terminals;
        this.preview = preview;
    }

    @GetMapping
    @PreAuthorize("@ss.hasPermi('media:monitor:view')")
    public AjaxResult overview()
    {
        var devices = terminals.listAll().stream().map(t -> new Display(t.terminalId(), t.terminalName(),
            terminals.isOnline(t), t.currentTitle(), t.idleSeconds())).toList();
        return AjaxResult.success(new Board(mqtt.connected(), TemperatureMqtt.TOPIC, monitor.snapshot(),
            devices, monitor.history()));
    }

    @PostMapping("/simulator")
    @PreAuthorize("@ss.hasPermi('media:monitor:control') and @ss.hasPermi('media:monitor:view')")
    @Log(title = "温度模拟器", businessType = BusinessType.UPDATE)
    public AjaxResult control(@Valid @RequestBody Command command)
    {
        monitor.control(command.running(), command.terminalId(), command.temperature());
        return AjaxResult.success(monitor.snapshot());
    }

    @GetMapping("/preview")
    @PreAuthorize("@ss.hasPermi('media:monitor:preview') and @ss.hasPermi('media:monitor:view')")
    public ResponseEntity<byte[]> preview(@RequestParam long event)
    {
        byte[] jpeg = preview.current(event);
        if (jpeg == null) return ResponseEntity.noContent().cacheControl(CacheControl.noStore()).build();
        return ResponseEntity.ok().cacheControl(CacheControl.noStore()).contentType(MediaType.IMAGE_JPEG).body(jpeg);
    }

    public record Command(@NotNull Boolean running, String terminalId, @NotNull Double temperature) {}
    public record Display(String id, String name, boolean online, String title, long idleSeconds) {}
    public record Board(boolean connected, String topic, TemperatureMonitor.Snapshot sensor,
                        List<Display> terminals, List<Map<String, Object>> history) {}
}
