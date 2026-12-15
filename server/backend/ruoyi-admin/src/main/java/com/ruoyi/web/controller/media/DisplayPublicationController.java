package com.ruoyi.web.controller.media;

import java.time.Instant;
import java.util.UUID;
import org.springframework.core.io.FileSystemResource;
import org.springframework.core.io.Resource;
import org.springframework.http.CacheControl;
import org.springframework.http.MediaType;
import org.springframework.http.ResponseEntity;
import org.springframework.security.access.prepost.PreAuthorize;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;
import com.ruoyi.common.core.domain.AjaxResult;
import com.ruoyi.media.domain.MediaAsset;
import com.ruoyi.media.domain.Publication;
import com.ruoyi.media.service.PublicationMediaStorage;
import com.ruoyi.media.service.PublicationService;

@RestController
@RequestMapping("/api/display")
public class DisplayPublicationController
{
    private final PublicationService publications;
    private final PublicationMediaStorage media;

    public DisplayPublicationController(PublicationService publications, PublicationMediaStorage media)
    {
        this.publications = publications;
        this.media = media;
    }

    @GetMapping("/publications")
    @PreAuthorize("@ss.hasPermi('media:display:read')")
    public AjaxResult listPublished()
    {
        return AjaxResult.success(publications.listPublished().stream().map(DisplayItem::from).toList());
    }

    @GetMapping("/assets/{resourceId}")
    @PreAuthorize("@ss.hasPermi('media:display:read')")
    public ResponseEntity<Resource> getAsset(@PathVariable UUID resourceId)
    {
        MediaAsset asset = publications.getPublishedAsset(resourceId);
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

    private record DisplayItem(String id, String title, String type, String content, int version,
                               String resourceId, String resourceUrl,
                               Instant publishedAt, Instant updatedAt)
    {
        static DisplayItem from(Publication publication)
        {
            return new DisplayItem(Long.toString(publication.id()), publication.title(), publication.type(),
                publication.content(), publication.version(), publication.resourceId(),
                publication.resourceId() == null ? null : "/api/display/assets/" + publication.resourceId(),
                publication.publishedAt(), publication.updatedAt());
        }
    }
}
