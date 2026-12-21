package com.ruoyi.media.mapper;

import java.util.List;
import org.apache.ibatis.annotations.Param;
import com.ruoyi.media.domain.MediaAsset;
import com.ruoyi.media.domain.Publication;

public interface PublicationMapper
{
    List<Publication> selectManaged();

    Publication selectAlarm(@Param("deviceId") String deviceId);

    List<Publication> selectPublished(@Param("terminalId") String terminalId,
                                      @Param("includeLive") boolean includeLive);

    boolean canPlayLive(@Param("id") long id, @Param("version") int version,
                        @Param("terminalId") String terminalId);

    int insertDraft(@Param("title") String title, @Param("content") String content,
                    @Param("author") String author, @Param("targetTerminalId") String targetTerminalId);

    int insertAsset(MediaAsset asset);

    int insertMediaDraft(@Param("title") String title, @Param("content") String content,
                         @Param("author") String author, @Param("type") String type,
                         @Param("resourceId") String resourceId,
                         @Param("targetTerminalId") String targetTerminalId);

    String selectResourceId(long publicationId);

    MediaAsset selectPublishedAsset(@Param("resourceId") String resourceId,
                                    @Param("terminalId") String terminalId);

    int updateContent(@Param("id") long id, @Param("expectedVersion") int expectedVersion,
                      @Param("type") String type, @Param("title") String title,
                      @Param("content") String content,
                      @Param("targetTerminalId") String targetTerminalId);

    int transition(@Param("id") long id, @Param("expectedVersion") int expectedVersion,
                   @Param("previousStatus") String previousStatus, @Param("newStatus") String newStatus);
}
