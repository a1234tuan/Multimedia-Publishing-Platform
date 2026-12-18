package com.ruoyi.media.service;

import java.util.List;
import java.util.regex.Pattern;
import org.springframework.stereotype.Service;
import com.ruoyi.common.exception.ServiceException;
import com.ruoyi.media.domain.MediaTerminal;
import com.ruoyi.media.mapper.TerminalMapper;

@Service
public class TerminalService
{
    public static final long HEARTBEAT_TIMEOUT_SECONDS = 15L;
    private static final Pattern TERMINAL_ID_PATTERN = Pattern.compile("^[A-Za-z0-9._-]{1,64}$");

    private final TerminalMapper mapper;

    public TerminalService(TerminalMapper mapper)
    {
        this.mapper = mapper;
    }

    public void recordHeartbeat(String terminalId, String terminalName, String clientIp, String currentTitle)
    {
        String cleanId = requireTerminalId(terminalId);
        String cleanName = terminalName == null ? "" : terminalName.strip();
        if (cleanName.isEmpty() || cleanName.length() > 80)
        {
            throw new ServiceException("终端名称不能为空且不超过 80 字", 400);
        }
        String cleanIp = clientIp == null ? "" : clientIp.strip();
        if (cleanIp.length() > 64)
        {
            cleanIp = cleanIp.substring(0, 64);
        }
        String cleanTitle = currentTitle == null ? "" : currentTitle.strip();
        if (cleanTitle.length() > 120)
        {
            cleanTitle = cleanTitle.substring(0, 120);
        }
        mapper.upsertHeartbeat(cleanId, cleanName, cleanIp, cleanTitle);
    }

    public void markOffline(String terminalId)
    {
        String cleanId = requireTerminalId(terminalId);
        mapper.markOffline(cleanId);
    }

    public List<MediaTerminal> listAll()
    {
        return mapper.selectAll();
    }

    public boolean exists(String terminalId)
    {
        return terminalId != null && !terminalId.isBlank() && mapper.exists(terminalId.strip()) > 0;
    }

    public boolean isOnline(MediaTerminal terminal)
    {
        return !terminal.loggedOut() && terminal.idleSeconds() <= HEARTBEAT_TIMEOUT_SECONDS;
    }

    public static String normalizeOptionalTerminalId(String terminalId)
    {
        if (terminalId == null || terminalId.isBlank())
        {
            return null;
        }
        return requireTerminalId(terminalId);
    }

    private static String requireTerminalId(String terminalId)
    {
        String clean = terminalId == null ? "" : terminalId.strip();
        if (!TERMINAL_ID_PATTERN.matcher(clean).matches())
        {
            throw new ServiceException("终端编号格式无效", 400);
        }
        return clean;
    }
}
