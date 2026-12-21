package com.ruoyi.web.controller.media;

import java.time.Instant;
import java.util.UUID;
import jakarta.servlet.http.HttpServletRequest;
import jakarta.validation.Valid;
import jakarta.validation.constraints.NotBlank;
import jakarta.validation.constraints.Size;
import org.springframework.core.io.FileSystemResource;
import org.springframework.core.io.Resource;
import org.springframework.http.CacheControl;
import org.springframework.http.MediaType;
import org.springframework.http.ResponseEntity;
import org.springframework.security.access.prepost.PreAuthorize;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestBody;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;
import com.ruoyi.common.core.domain.AjaxResult;
import com.ruoyi.media.domain.MediaAsset;
import com.ruoyi.media.domain.Publication;
import com.ruoyi.media.service.LiveAccessService;
import com.ruoyi.media.service.PublicationMediaStorage;
import com.ruoyi.media.service.PublicationService;
import com.ruoyi.media.service.TemperatureMonitor;
import com.ruoyi.media.service.TerminalService;

@RestController
@RequestMapping("/api/display")
public class DisplayPublicationController
{
    private final PublicationService publications;
    private final PublicationMediaStorage media;
    private final TerminalService terminals;
    private final LiveAccessService liveAccess;

    public DisplayPublicationController(PublicationService publications,
                                        PublicationMediaStorage media,
                                        TerminalService terminals, LiveAccessService liveAccess)
    {
        this.publications = publications;
        this.media = media;
        this.terminals = terminals;
        this.liveAccess = liveAccess;
    }

    @GetMapping("/publications")
    @PreAuthorize("@ss.hasPermi('media:display:read')")
    public AjaxResult listPublished(@RequestParam(required = false) String terminalId,
                                    @RequestParam(defaultValue = "false") boolean includeLive)
    {
        String terminal = TerminalService.normalizeOptionalTerminalId(terminalId);
        // Older displays reject a complete snapshot if one item has an unknown type.
        var items = publications.listPublished(terminal, includeLive && terminal != null).stream()
            .map(row -> DisplayItem.from(row, "live".equals(row.type()) ? liveAccess.issue(row, terminal) : null))
            .toList();
        return AjaxResult.success(items);
    }

    @GetMapping("/assets/{resourceId}")
    @PreAuthorize("@ss.hasPermi('media:display:read')")
    public ResponseEntity<Resource> getAsset(@PathVariable UUID resourceId,
                                             @RequestParam(required = false) String terminalId)
    {
        MediaAsset asset = publications.getPublishedAsset(resourceId, terminalId);
        if (asset == null || !media.isReadable(resourceId))
        {
            return ResponseEntity.notFound().cacheControl(CacheControl.noStore()).build();
        }
        return ResponseEntity.ok()
            .contentType(MediaType.parseMediaType(asset.contentType()))
            .contentLength(asset.sizeBytes())
            .cacheControl(CacheControl.noStore())
            .body(new FileSystemResource(media.pathTo(resourceId)));
    }

    @PostMapping("/heartbeat")
    @PreAuthorize("@ss.hasPermi('media:display:read')")
    public AjaxResult heartbeat(@Valid @RequestBody HeartbeatRequest request, HttpServletRequest httpRequest)
    {
        terminals.recordHeartbeat(request.terminalId(), request.terminalName(),
            httpRequest.getRemoteAddr(), request.currentTitle());
        return AjaxResult.success();
    }

    @PostMapping("/offline")
    @PreAuthorize("@ss.hasPermi('media:display:read')")
    public AjaxResult offline(@Valid @RequestBody OfflineRequest request)
    {
        terminals.markOffline(request.terminalId());
        return AjaxResult.success();
    }

    public record HeartbeatRequest(
        @NotBlank(message = "缺少终端编号") @Size(max = 64, message = "终端编号无效") String terminalId,
        @NotBlank(message = "缺少终端名称") @Size(max = 80, message = "终端名称最多 80 字") String terminalName,
        @Size(max = 120, message = "展示标题最多 120 字") String currentTitle)
    {
    }

    public record OfflineRequest(
        @NotBlank(message = "缺少终端编号") @Size(max = 64, message = "终端编号无效") String terminalId)
    {
    }

    private record DisplayItem(String id, String title, String type, String content, int version,
                               String resourceId, String resourceUrl,
                               String targetTerminalId, String liveTicket, boolean alarm,
                               Instant publishedAt, Instant updatedAt)
    {
        static DisplayItem from(Publication publication, String liveTicket)
        {
            return new DisplayItem(Long.toString(publication.id()), publication.title(), publication.type(),
                publication.content(), publication.version(), publication.resourceId(),
                publication.resourceId() == null ? null : "/api/display/assets/" + publication.resourceId(),
                publication.targetTerminalId(), liveTicket,
                "live".equals(publication.type()) && TemperatureMonitor.DEVICE.equals(publication.autoSource()),
                publication.publishedAt(), publication.updatedAt());
        }
    }
}
