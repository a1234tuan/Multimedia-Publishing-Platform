package com.ruoyi.media.domain;

import java.time.Instant;

public record MediaTerminal(
    String terminalId,
    String terminalName,
    String clientIp,
    String currentTitle,
    boolean loggedOut,
    long idleSeconds,
    Instant lastSeenAt,
    Instant createdAt)
{
}
