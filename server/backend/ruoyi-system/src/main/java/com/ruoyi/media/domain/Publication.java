package com.ruoyi.media.domain;

import java.time.Instant;
import com.fasterxml.jackson.databind.annotation.JsonSerialize;
import com.fasterxml.jackson.databind.ser.std.ToStringSerializer;

public record Publication(
    @JsonSerialize(using = ToStringSerializer.class) long id,
    String title,
    String type,
    String content,
    String status,
    int version,
    String resourceId,
    String targetTerminalId,
    String targetTerminalName,
    Instant publishedAt,
    Instant updatedAt)
{
}
