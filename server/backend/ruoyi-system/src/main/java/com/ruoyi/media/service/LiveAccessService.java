package com.ruoyi.media.service;

import java.util.UUID;
import java.util.concurrent.TimeUnit;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import org.springframework.stereotype.Service;
import com.ruoyi.common.core.redis.RedisCache;
import com.ruoyi.media.domain.Publication;
import com.ruoyi.media.mapper.PublicationMapper;

@Service
public class LiveAccessService
{
    private static final String KEY_PREFIX = "media:live:ticket:";
    private static final Pattern TICKET_QUERY = Pattern.compile("ticket=([0-9a-f]{32})");

    private final RedisCache cache;
    private final PublicationMapper publications;

    public LiveAccessService(RedisCache cache, PublicationMapper publications)
    {
        this.cache = cache;
        this.publications = publications;
    }

    // Only issue a short-lived playback grant for an already filtered display row.
    public String issue(Publication publication, String terminalId)
    {
        String ticket = UUID.randomUUID().toString().replace("-", "");
        String grant = publication.id() + ":" + publication.version() + ":" + terminalId;
        cache.setCacheObject(KEY_PREFIX + ticket, grant, 20, TimeUnit.SECONDS);
        return ticket;
    }

    public boolean canRead(String query)
    {
        Matcher match = TICKET_QUERY.matcher(query);
        if (!match.matches())
        {
            return false;
        }
        String grant = cache.getCacheObject(KEY_PREFIX + match.group(1));
        if (grant == null)
        {
            return false;
        }
        String[] parts = grant.split(":", 3);
        return publications.canPlayLive(Long.parseLong(parts[0]), Integer.parseInt(parts[1]), parts[2]);
    }
}
