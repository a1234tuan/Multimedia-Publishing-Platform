package com.ruoyi.web.controller.media;

import java.time.Instant;
import java.util.List;
import org.springframework.security.access.prepost.PreAuthorize;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;
import com.ruoyi.common.core.domain.AjaxResult;
import com.ruoyi.media.domain.MediaTerminal;
import com.ruoyi.media.service.TerminalService;

@RestController
@RequestMapping("/media/terminal")
public class TerminalController
{
    private final TerminalService terminals;

    public TerminalController(TerminalService terminals)
    {
        this.terminals = terminals;
    }

    @GetMapping("/list")
    @PreAuthorize("@ss.hasPermi('media:terminal:list') or @ss.hasPermi('media:publication:list')")
    public AjaxResult list()
    {
        List<TerminalView> items = terminals.listAll().stream()
            .map(t -> TerminalView.from(t, terminals.isOnline(t)))
            .toList();
        long onlineCount = items.stream().filter(TerminalView::online).count();
        long offlineCount = items.size() - onlineCount;
        return AjaxResult.success(new TerminalSummary(
            items.size(),
            onlineCount,
            offlineCount,
            TerminalService.HEARTBEAT_TIMEOUT_SECONDS,
            items));
    }

    public record TerminalSummary(
        int totalCount,
        long onlineCount,
        long offlineCount,
        long timeoutSeconds,
        List<TerminalView> terminals)
    {
    }

    public record TerminalView(
        String terminalId,
        String terminalName,
        String clientIp,
        String currentTitle,
        boolean online,
        String statusText,
        long idleSeconds,
        Instant lastSeenAt,
        Instant createdAt)
    {
        static TerminalView from(MediaTerminal terminal, boolean online)
        {
            String statusText = online ? "在线" : (terminal.loggedOut() ? "已退出" : "心跳超时");
            return new TerminalView(
                terminal.terminalId(),
                terminal.terminalName(),
                terminal.clientIp(),
                terminal.currentTitle(),
                online,
                statusText,
                terminal.idleSeconds(),
                terminal.lastSeenAt(),
                terminal.createdAt());
        }
    }
}
