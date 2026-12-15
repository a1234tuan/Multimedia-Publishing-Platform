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
| POST | `/media/publication/{id}/publish` | 校验并发布草稿 | `media:publication:publish` |
| POST | `/media/publication/{id}/withdraw` | 退回草稿 | `media:publication:withdraw` |
| GET | `/api/display/publications` | 已发布文字、图片和视频通知的完整快照 | `media:display:read` |
| GET | `/api/display/assets/{resourceId}` | 下载仍处于发布状态的媒体 | `media:display:read` |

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
