package com.ruoyi.media.mapper;

import java.util.List;
import org.apache.ibatis.annotations.Param;
import com.ruoyi.media.domain.MediaTerminal;

public interface TerminalMapper
{
    int upsertHeartbeat(@Param("terminalId") String terminalId,
                        @Param("terminalName") String terminalName,
                        @Param("clientIp") String clientIp,
                        @Param("currentTitle") String currentTitle);

    int markOffline(@Param("terminalId") String terminalId);

    List<MediaTerminal> selectAll();

    int exists(@Param("terminalId") String terminalId);
}
