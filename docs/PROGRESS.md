# 当前进度

**更新** 2026 年 12 月 21 日

**告警优先级与 MP4 断点续播修复**　已更新正式若依后端与 Qt 入口。高温期间，改投、重新发布普通直播和手动选择均不能切走告警。告警结束后先恢复有效的普通直播，否则恢复本次登录中原先选中的可见媒体；若恢复的是 MP4，自动从切离时的播放秒数续播（播完、撤销或退出登录后清零）。同机两个展示窗口与 WMF/FFmpeg 自动化测试已验证，详见 [测试记录](TEST_PLAN.md#告警优先级与恢复)。

**Phase 6 监控大屏与温度告警联动**　已部署到本机。管理员从 [监控大屏](http://127.0.0.1:5173/media/monitor) 控制 TEMP-001 模拟上报，若依收到 MQTT 消息后按温度定向发布或撤销告警直播。支持实时仪表与曲线、设备心跳、告警历史、现场预览和全屏。演示步骤见 [README](../README.md#演示温度告警与视频联动)。

本轮在同机两个正式 Qt 窗口上分别验证了动态测试图和手机 Larix 真机直播。用户确认 55℃ 时“2号展厅终端”自动切入并跟随手机移动，一号保持原视频。47℃ 时仍为同一告警，40℃ 时二号断开直播，两端心跳恢复原视频标题。旧的“2号值班终端”属于另一条登记记录。温度模拟、阈值、单目标限制和本机中继属于自主扩展，导师的基础验收范围保持原样。

**手机直播发布** 若依“通知管理”已接入 QtCam 单路手机直播。真实后端与同机两个 Qt 窗口完成定向、改投、广播和撤销联调。手机真机定向给 2 号值班终端，用户确认只有该窗口显示随动画面。演示入口和步骤见 [README](../README.md#手机直播定向发布)。

**里程碑** Phase 0–4 已存档（`25540fc`）。终端监控和定向发布已存档（`c3944a9`）。手机直播扩展已部署到本机，验证记录见 [测试计划](TEST_PLAN.md)。

## 已完成

- 初始化 Git 仓库后导入两个固定版本的若依源码并保留许可证。前端依赖由 npm 锁文件固定。
- 使用项目自己的 MySQL 和 Memurai 实例，导入若依系统表与 Quartz 表。管理员初始密码已更换。建立无角色的专用探针账号。密码、令牌签名密钥及数据库文件由忽略目录管理。
- Maven 构建若依 3.9.3 / Spring Boot 3.5.16 成功。浏览器通过真实验证码登录 Vue 管理端并打开通知公告，Vue 完成锁文件重装和生产构建。浏览器截图位于 `.local/web-admin-notices.png`。
- CMake 已用配套 MinGW 构建 `ruoyi-notice-probe.exe`。Qt 程序用专用展示账号异步调用 `GET /system/notice/listTop`，窗口显示来自 MySQL 种子数据的 3 条公告，拒绝无效令牌并处理连接拒绝。该账号请求管理列表得到业务码 403。Qt 截图位于 `.local/qt-notices.png`。
- 单独的 Qt Multimedia 验证程序读取 H.264/AAC MP4，播放至结束，收到 75 帧有效视频，识别到音轨。验收证据与边界见 [测试计划](TEST_PLAN.md)。
- CodeGraph 已初始化并建立本地索引。
- MySQL 已应用文字通知迁移。若依后台可新建、编辑、发布与撤销。`display_probe` 已分配“信息展示端”角色，展示清单可读，管理列表与写入均返回业务码 403。
- Qt 正式展示端 `multimedia-display.exe` 已在 `.local/display` 准备好并通过本机测试。内置若依验证码登录，也可立即刷新。后台发布后 Qt 轮询显示标题与正文，编辑后更新，撤销后自动移除。浏览器与 Qt 同次联调的截图位于 `.local/phase2-web-published.png`、`.local/phase2-published.png`、`.local/phase2-edited.png` 和 `.local/phase2-withdrawn.png`。
- 用户手动创建、发布并撤销了一条自己的文字通知。观察到同一条记录由草稿变为已发布、再回到草稿；Qt 列表先出现该条，后自动移除。保留用户创建的草稿。
- 已执行图片迁移，在通知管理原入口增加 PNG/JPEG 上传。浏览器保存图片草稿，后台发布后 Qt 自动取图并显示，撤销后 Qt 清空画面且资源接口返回 404。JPEG 与原文字发布同步均已回归。
- 用户自行上传并发布了一张图片。观察到 Qt 加载并显示该图片；用户撤销同一条通知后，Qt 列表和画面同步移除，后台保留草稿与资源。
- 本机图片版 Qt 可执行文件位于 `.local/display/multimedia-display.exe`；合成测试图位于 `.local/image-demo.png`。联调截图见 `.local/image-web-published.png`、`.local/image-qt-published.png`、`.local/image-qt-jpeg.png`。旧文本草稿已保留，验证用的合成草稿与对应文件已定向清理。
- 同一若依页面现在可以上传 MP4。后端复用现有资产表与展示权限，使用 `ffprobe` 检查视频轨道。Qt 下载到临时文件后播放，定时同步或编辑说明时不重播，撤销后停播、清除通知及临时文件。
- 用 60 秒 H.264/AAC 合成片实测浏览器上传、Qt 真实画面渲染、播放秒数前进和播放中的撤销，原有文字和图片也进行了回归。新版客户端位于 `.local/display/multimedia-display.exe`，静音样片位于 `.local/video-demo.mp4`，播放画面证据位于 `.local/video-qt-rendered.png`。
- 用户亲手上传并发布 MP4。实测 Qt 已显示视频并推进播放秒数；撤销同一条后，Qt 停播且移除了列表项和临时文件。后台保留该视频草稿。
- 将三端的单个 MP4 上限统一从 50 MiB 提高到 100 MiB。浏览器已接受用户的一份 64.81 MiB 文件，另用 64.76 MiB 合成视频验证上传、Qt 播放及撤销。超限提示显示文件实际大小。
- 定位到本机 Qt FFmpeg 后端发生音频声道转换错误。客户端优先使用已部署的 Windows Media Foundation 插件。在实际展示端用有声素材验证 Realtek 输出收到信号，撤销后音频峰值归零。用户之前上传的原片草稿可直接重新发布。
- 发布文字、图片和 MP4 的基线已提交为 `8e14362`，并推送到 GitHub 的 `main`。[基线提交](https://github.com/a1234tuan/Multimedia-Publishing-Platform/commit/8e14362483fc8b0ac7383303b12457e7b366be5e)
- Phase 3 已通过同机双实例测试。两个独立 Qt 登录会话连到同一若依服务，均通过轮询收到新通知、文字的标题与正文修改以及撤销。两个窗口分别切回同一图片和视频，客户端日志各记录一次下载和一次缓存命中。播放中撤销后，确认两个窗口均停播，并删除各自的视频临时文件。实测记录见 [测试计划](TEST_PLAN.md#phase-3-双客户端与缓存联调结果)。
- Phase 4 Qt 展示端升级已编译并部署到 `.local/display/multimedia-display.exe`：
  - 支持登录页配置并持久化服务端地址（`QSettings` 仅保存地址，不存密码或令牌），严格校验仅允许本机回环 HTTP 或 HTTPS，并支持展示页“退出登录”返回切换服务端。
  - 媒体资源下载（图片/视频）收到 HTTP 401/403 时同步触发会话失效回登录页；在线状态下单个资源失败不再每 3 秒无限重下，支持点击“立即同步”或断线重连后自动重试。
  - 界面升级为现代卡片风格 QSS：顶部实时连接状态徽章（在线/同步中/连接断开）、左侧带 `[文字]/[图片]/[视频]` 标签与版本/发布时间的通知卡片、右侧类型徽章与深色媒体舞台、视频播放区增加时长进度与静音/音量滑块，并支持一键/F11 **全屏展板模式**（Esc 退出）。
  - 实测真实若依登录页连接 `127.0.0.1:8080` 正常加载验证码（`.local/phase4-login-real.png`）；用本机回环故障注入服务实测在线 → 停服（红标“连接断开”并保留当前内容）→ 恢复（绿标“已恢复连接”并自动同步更新后的版本，`.local/phase4-ui-offline.png`、`.local/phase4-ui-recovered.png`）。
- 本地新增一键启停脚本 `.local/一键启动演示服务.bat` 与 `.local/一键停止演示服务.bat`，实测按顺序拉起并健康检查 4 个服务及一键停止均退出码 0。
- 新增物联网拓展模块（终端心跳监控 + 后台在线状态 + 定向发布）：
  - 数据库已幂等执行 `server/backend/sql/phase5_terminal_targeting.sql`：新建 `media_terminal` 表、`media_publication.target_terminal_id` 列及若依“终端监控”菜单（`media:terminal:list`）。
  - 后端新增 `TerminalController` / `TerminalService` / `TerminalMapper`，实现 `POST /api/display/heartbeat`、`POST /api/display/offline`、`GET /media/terminal/list`（基于数据库时间戳 15 秒心跳超时 + 主动退出双判定），并扩展发布与媒体下载接口按 `terminalId` 做广播/定向过滤与 404 防越权。
  - Vue 后台新增“信息发布 → 终端监控”页面（在线/离线卡片、3 秒自动刷新、IP 与当前展示标题），并在“通知管理”支持选择“全部终端”或指定终端定向发布。
  - Qt 客户端登录页新增“终端名”输入并持久化，顶部显示终端铭牌，列表与详情显示“定向推送”标签，上线后每 5 秒上报心跳，切换通知即时更新上报标题，退出登录主动上报离线。
  - Maven、Vite 生产构建与 Qt 编译部署全部零错误通过；真实后端新接口 401 鉴权检查通过；双 Qt 实例实测截图见 `.local/phase5-qt-login.png`、`.local/phase5-qt-terminal-a.png`、`.local/phase5-qt-terminal-b.png`。

## 本机环境

| 项 | 实测状态 |
| --- | --- |
| Windows / Git | Windows 11 家庭版 x64，Build 26100。Git 2.49.0。 |
| Qt | Qt 6.9.1 MinGW 64，Qt Creator 17.0.0，Widgets、Network、Multimedia、MultimediaWidgets 与 FFmpeg 插件可用。Qt 6.8.3 目录存在，本轮使用 6.9.1。 |
| C++ | 配套 GNU 13.1.0 已编译并运行。PATH 上是另一套 MinGW。Visual Studio 2022 有 14.36、14.44 MSVC 工具集，本轮未用该套构建。 |
| CMake / Ninja | CMake 4.0.3、Ninja 1.12.1，已实际使用。 |
| Java / Maven | 默认 `JAVA_HOME` 与 PATH 是 JDK 8u251。启动和构建用进程级 JDK 17.0.19，Maven 3.9.16。JDK 21 目录存在。 |
| Node / npm | 24.16.0 / 11.13.0，前端安装并构建成功。 |
| MySQL | 已装 8.0.33，系统服务运行在 3306。本项目独立实例 13306 已导入数据，若依连接通过。 |
| Redis / Memurai | 原生 Windows Redis 3.0.504 服务已停。现有 Memurai 服务在 6379。本项目独立 Memurai 4.2.0，兼容 API 7.4.3，16379 实测 PONG 并承载若依会话。 |
| Docker / WSL | Docker CLI 29.5.3 存在，引擎未运行。WSL 已列出 Ubuntu 和 Docker Desktop 发行版，检查时都处于停止状态。原生开发路径无需启动它们。 |

工具链路径、当前账号文件和重启方式见 [README](../README.md)。开发端口 5173、8080、13306 与 16379 使用回环地址。

首次启动产生的上游默认日志留在 `D:\home\ruoyi\logs`。重启后已确认项目日志写入 `.local/logs`。Windows 持有运行中的后端 JAR 时会阻止 Maven 重打包，已切换为先构建、再运行 `.local` 中的副本。

## 下一步

1. 在浏览器手动走一遍新建直播、选择终端、发布和撤销，检查真实若依终端监控页的在线和心跳超时标识。
2. 跨物理机联调需另行配置网络地址、证书和直播读取范围。
