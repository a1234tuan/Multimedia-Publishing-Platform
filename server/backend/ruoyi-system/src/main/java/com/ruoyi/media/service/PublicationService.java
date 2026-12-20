package com.ruoyi.media.service;

import java.util.List;
import java.util.UUID;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.transaction.support.TransactionSynchronization;
import org.springframework.transaction.support.TransactionSynchronizationManager;
import org.springframework.web.multipart.MultipartFile;
import com.ruoyi.common.exception.ServiceException;
import com.ruoyi.media.domain.MediaAsset;
import com.ruoyi.media.domain.Publication;
import com.ruoyi.media.mapper.PublicationMapper;

@Service
public class PublicationService
{
    private final PublicationMapper mapper;
    private final PublicationMediaStorage media;
    private final TerminalService terminals;

    public PublicationService(PublicationMapper mapper, PublicationMediaStorage media, TerminalService terminals)
    {
        this.mapper = mapper;
        this.media = media;
        this.terminals = terminals;
    }

    public List<Publication> listManaged()
    {
        return mapper.selectManaged();
    }

    public List<Publication> listPublished(String terminalId, boolean includeLive)
    {
        return mapper.selectPublished(TerminalService.normalizeOptionalTerminalId(terminalId), includeLive);
    }

    public void saveLiveDraft(String title, String caption, String author, String targetTerminalId)
    {
        mapper.insertMediaDraft(title.strip(), caption.strip(), author, "live", null,
            resolveTargetTerminal(targetTerminalId));
    }

    public void saveDraft(String title, String content, String author, String targetTerminalId)
    {
        String target = resolveTargetTerminal(targetTerminalId);
        mapper.insertDraft(title.strip(), content.strip(), author, target);
    }

    public void editText(long id, int expectedVersion, String title, String content, String targetTerminalId)
    {
        String target = resolveTargetTerminal(targetTerminalId);
        requireUpdate(mapper.updateContent(id, expectedVersion, "text", title.strip(), content.strip(), target));
    }

    @Transactional
    public void saveMediaDraft(String title, String caption, String author, MultipartFile file,
                               String type, String targetTerminalId)
    {
        String target = resolveTargetTerminal(targetTerminalId);
        MediaAsset asset = switch (type)
        {
            case "image" -> media.storeImage(file);
            case "video" -> media.storeVideo(file);
            default -> throw new IllegalArgumentException("Unsupported publication type");
        };
        TransactionSynchronizationManager.registerSynchronization(new TransactionSynchronization()
        {
            @Override
            public void afterCompletion(int status)
            {
                if (status == STATUS_ROLLED_BACK)
                {
                    media.remove(UUID.fromString(asset.id()));
                }
            }
        });
        mapper.insertAsset(asset);
        mapper.insertMediaDraft(title.strip(), caption.strip(), author, type, asset.id(), target);
    }

    public void editMedia(long id, int expectedVersion, String title, String caption,
                          String type, String targetTerminalId)
    {
        String target = resolveTargetTerminal(targetTerminalId);
        requireUpdate(mapper.updateContent(id, expectedVersion, type, title.strip(), caption.strip(), target));
    }

    public MediaAsset getPublishedAsset(UUID resourceId, String terminalId)
    {
        return mapper.selectPublishedAsset(resourceId.toString(),
            TerminalService.normalizeOptionalTerminalId(terminalId));
    }

    public void publish(long id, int expectedVersion)
    {
        String resourceId = mapper.selectResourceId(id);
        if (resourceId != null && !media.isReadable(UUID.fromString(resourceId)))
        {
            throw new ServiceException("媒体文件不可用，无法发布", 409);
        }
        requireUpdate(mapper.transition(id, expectedVersion, "draft", "published"));
    }

    public void withdraw(long id, int expectedVersion)
    {
        requireUpdate(mapper.transition(id, expectedVersion, "published", "draft"));
    }

    private String resolveTargetTerminal(String targetTerminalId)
    {
        String normalized = TerminalService.normalizeOptionalTerminalId(targetTerminalId);
        if (normalized != null && !terminals.exists(normalized))
        {
            throw new ServiceException("目标终端不存在，请刷新终端列表后重试", 400);
        }
        return normalized;
    }

    private void requireUpdate(int updatedRows)
    {
        if (updatedRows != 1)
        {
            throw new ServiceException("通知已变化，请刷新列表后重试", 409);
        }
    }
}
