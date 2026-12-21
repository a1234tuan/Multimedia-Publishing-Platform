# 接口规格

## Phase 1 已验证的若依上游接口

默认 API 源为 `http://127.0.0.1:8080`，Web 开发代理会从 `/dev-api` 转发。实际权限配置位于 `SecurityConfig`，登录入口位于 `SysLoginController`，`TokenService` 用 JWT 关联 Redis 中的登录会话。

| 方式 | 路径 | 用途和权限 |
| --- | --- | --- |
| GET | `/captchaImage` | 登录前获取 `captchaEnabled`，启用时返回验证码图片的 Base64 与 `uuid`。 |
| POST | `/login` | 提交 `username`、`password`、`code`、`uuid`，成功后从顶层 `token` 取登录令牌。 |
| GET | `/system/notice/listTop` | 登录后查询正常公告，返回 `code`、`data` 数组和 `unreadCount`。读取 `data[*].noticeTitle`。 |
| GET | `/system/notice/list` | 管理列表使用 `system:notice:list`，无角色展示探针账号实测业务码 403。 |
| POST | `/logout` | 带令牌结束当前登录会话。 |

传递 `Authorization: Bearer <token>`。处理传输失败、HTTP 状态与若依 JSON 的 `code`。本地实测无有效令牌时公告接口返回业务码 401。

## Phase 2 通知接口

沿用若依管理端认证。发送方通过 `media:publication:*` 下的具体权限操作，展示方使用专用 `media:display:read`。Qt 对所有确认的同源 API 发送展示账号会话令牌，令牌放进程内存。失效时提示重新登录。

| 方式 | 路径 | 意图 | 权限 |
| --- | --- | --- | --- |
| GET | `/media/publication/list` | 管理端分页查看草稿和已发布条目 | `media:publication:list` |
| POST | `/media/publication` | 创建草稿 | `media:publication:add` |
| PUT | `/media/publication/{id}` | 修改文字 | `media:publication:edit` |
| POST | `/media/publication/images` | 上传单张图片并保存为图片草稿 | `media:publication:add` 与 `media:publication:upload` |
| PUT | `/media/publication/{id}/image` | 修改图片通知的标题和说明 | `media:publication:edit` |
| POST | `/media/publication/videos` | 上传单个 MP4 并保存为视频草稿 | `media:publication:add` 与 `media:publication:upload` |
| PUT | `/media/publication/{id}/video` | 修改视频通知的标题和说明 | `media:publication:edit` |
| POST | `/media/publication/live` | 保存手机直播草稿 | `media:publication:add` |
| PUT | `/media/publication/{id}/live` | 修改直播标题、说明及目标终端 | `media:publication:edit` |
| POST | `/media/publication/{id}/publish` | 校验并发布草稿 | `media:publication:publish` |
| POST | `/media/publication/{id}/withdraw` | 退回草稿 | `media:publication:withdraw` |
| GET | `/media/terminal/list` | 管理端查看所有已接入终端及在线/离线统计 | `media:terminal:list` 或 `media:publication:list` |
| GET | `/api/display/publications` | 按 `terminalId` 获取快照，支持直播的客户端追加 `includeLive=true` | `media:display:read` |
| GET | `/api/display/assets/{resourceId}` | 下载仍处于发布状态的媒体（支持 `?terminalId=` 校验定向归属） | `media:display:read` |
| POST | `/api/display/heartbeat` | 展示终端每 5 秒上报心跳与当前展示标题 | `media:display:read` |
| POST | `/api/display/offline` | 展示终端退出登录时上报主动离线 | `media:display:read` |

后台列表接受 `pageNum`、`pageSize`，返回若依分页结构 `code`、`rows`、`total`。列表行包含 `content`、`status`、`version` 等编辑所需字段。写操作返回若依 `code` 和 `msg`，管理端在写成功后重读列表。创建提交 `title` 与 `content`，编辑额外提交 `expectedVersion`，发布与撤销只提交 `expectedVersion`。

图片与视频草稿使用 `multipart/form-data`，字段为 `title`、`file` 及可选的 `content`。修改说明使用 JSON，接受 `title`、`content` 和 `expectedVersion`。显示清单的图片和视频项分别为 `type: "image"` 或 `type: "video"`，包含 `resourceId` 和对应的 `/api/display/assets/{resourceId}`。文字的两个资源字段为空。资源 GET 返回二进制、实际内容类型、大小及 `Cache-Control: no-store`。发布前和撤销后，展示账号请求该文件返回 HTTP 404。

```json
{
  "code": 200,
  "msg": "操作成功",
  "data": [
    {
      "id": "1001",
      "title": "设备维护通知",
      "type": "text",
      "content": "今晚 8 点进行设备维护。",
      "version": 2,
      "publishedAt": "2026-12-14T10:00:00Z",
      "updatedAt": "2026-12-14T10:15:00Z"
    }
  ]
}
```

## 字段与状态约束

- `media_publication` 保存主键、标题（1–120 字符）、类型 `text|image|video`、正文或媒体说明（最多 10000 字符）、资源外键、状态 `draft|published`、版本、创建人和创建、更新、发布时间。文字正文必填。标识 `id` 在 JSON 中为字符串。
- 编辑、发布、撤销带 `expectedVersion`。服务端通过单条条件更新递增版本，版本或发布状态不匹配时返回若依业务码 409。发布列表按发布时间倒序、ID 降序排列，撤销后首次成功的快照移除该条记录。
- `media_asset` 保存资源 UUID、实际类型和长度。图片限制 PNG 和 JPEG、8 MiB、单边 8192 像素及总像素 1600 万。服务端验证内容后把文件放在独立的私有目录。编辑图片说明沿用同一资源编号。

视频限制为带视频轨道的 `.mp4`，上限 100 MiB。后端在存储前调用 `ffprobe` 检查容器与视频轨道。视频 GET 返回 `video/mp4`。Qt 异步写入一个临时文件，对完整下载检查字节数，再用 Qt Multimedia 播放。

## 单路手机直播

- 新建使用 JSON，必填 `title`，可选 `content`、`targetTerminalId`。编辑需要 `expectedVersion`。发布和撤销沿用通用状态接口。记录类型为 `live`，`resource_id` 为空。所有直播通知引用同一个 QtCam 源。
- 同时传入 `includeLive=true` 和有效终端编号时，授权范围内的直播行携带 `liveTicket`。旧客户端仍只接收原三种通知。播放凭据仅在内存使用，每轮成功同步更新，20 秒后过期。
- MediaMTX 通过本机回调 `POST /api/display/live/authorize` 获取 HTTP 204 或 403。中继配置限定推流端为手机热点网关和电脑 WLAN 地址，读取端限定回环 RTSP。每次建立播放连接时校验票据、类型、版本、发布状态和终端范围。已建立的会话由 Qt 在撤销、改投、退出或连续 15 秒未收到有效列表时主动关闭。
- 终端身份沿用客户端提供的 `terminalId`，同名终端默认共用编号。演示范围为受信任的本机客户端。

## 终端心跳监控与定向发布（Phase 5 拓展）

- 新增 `media_terminal` 表，保存 `terminal_id`（主键，1–64 位 ASCII）、`terminal_name`（1–80 字）、`client_ip`、`current_title`（当前展示标题）、`logged_out`（主动退出标记）、`last_seen_at`、`created_at`。
- `media_publication` 新增可空列 `target_terminal_id`：`NULL` 表示向全部终端广播；非空时仅对匹配 `terminalId` 的终端可见，且对应媒体资源接口 `/api/display/assets/{resourceId}?terminalId=` 同样校验定向归属，非目标终端返回 HTTP 404。
- 新建/编辑文字、图片、视频通知接口均支持可选字段 `targetTerminalId`。
- 终端在线状态由数据库侧实时计算 `idle_seconds = TIMESTAMPDIFF(SECOND, last_seen_at, CURRENT_TIMESTAMP(6))`，满足 `logged_out = 0` 且 `idle_seconds <= 15` 判定为在线，否则判定为离线（“已退出”或“心跳超时”）。
- Qt 登录页支持配置“终端名”，按名称 SHA-256 前 12 位生成稳定 `term-<hex>` 终端编号（也可通过环境变量 `RUOYI_TERMINAL_NAME`/`RUOYI_TERMINAL_ID` 指定），上线后每 5 秒上报心跳，切换画面立即上报最新标题，点击退出登录主动上报离线。

## Phase 6 监控大屏和温度联动

需先执行 `server/backend/sql/phase6_temperature.sql`，启用 `media.iot.enabled=true`。HTTP 沿用若依 Bearer 登录令牌。

| 方法 | 路径 | 返回或作用 | 需要的权限 |
| --- | --- | --- | --- |
| GET | `/media/monitor` | MQTT 状态、模拟器、温度、终端和最近 30 条告警 | `media:monitor:view` |
| POST | `/media/monitor/simulator` | 修改模拟设置，返回模拟器快照 | 查看及 `media:monitor:control` |
| GET | `/media/monitor/preview?event=<triggeredAt>` | 当前事件有可用预览时返回 JPEG，否则 HTTP 204。禁止缓存 | 查看及 `media:monitor:preview` |

控制请求示例，`terminalId` 替换为概览返回的登记编号。停止时传 `running=false`，仍需带数值温度。

```json
{"running":true,"temperature":55,"terminalId":"term-xxxxxxxxxxxx"}
```

- 温度 0–100℃，保留一位小数。启动时空目标、未知目标或越界温度返回业务码 400。运行中切换目标返回 409。停止后可重选。目标离线时可以发布，能否看到取决于终端是否在告警结束前上线同步。
- 概览 `data` 包含 `connected`、`topic`、`sensor`、`terminals` 和 `history`。设定值为 `sensor.setting`，实际温度取 `sensor.fresh` 为真时的最后一条 `readings[{time,value}]`。事件时间 `triggeredAt` 仅在 `active` 时有效。时间均为 Unix 毫秒。历史 `reason` 为空表示尚未结束，`normal / stop / timeout / restart` 分别表示降温、手动停止、上报超时或服务重启。
- MQTT 主题 `iot/room01/temperature`，QoS 1，不保留消息。JSON 字段为 `deviceId`（TEMP-001）、`runId`（每次设置更新生成）、`sentAt`（Unix 毫秒）和 `temperature`。丢弃非当前设置、过期、时间倒退、重复或超出有效范围的消息。展示端无需订阅 MQTT。
- 自动记录类型为 `live`，`auto_source=TEMP-001`。达到 50℃ 首次触发，低于 45℃ 才恢复。仅目标终端使用原来的 `includeLive=true` 约定获取票据。管理端不能通过普通通知操作更改自动记录。

### 展示列表的告警标记

`GET /api/display/publications` 每个对象新增布尔字段 `alarm`。只有 `type=live` 且数据库 `auto_source=TEMP-001` 的项为 true。普通直播及文字、图片、MP4 均为 false。管理端的发布和编辑请求无法指定该字段。告警与普通直播可以同时出现在展示列表中，原有终端过滤、发布时间排序和票据规则不变。

新版 Qt 对旧服务端缺失的标记按 false 处理。若标记类型错误或非直播项声称为告警，则拒绝该次快照。
