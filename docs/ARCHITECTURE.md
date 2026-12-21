# 系统架构

Phase 1 已跑通若依自带公告。Phase 2 已实现独立的文字、图片和 MP4 发布、轮询、下载、展示与撤销。Phase 3 已在同一台 Windows 机器上验证两个独立 Qt 进程同步，并加入客户端媒体缓存。

```mermaid
flowchart LR
    Admin[浏览器管理人员] --> Web[RuoYi-Vue3 管理后台]
    Web -->|管理 API 和文件上传| App[RuoYi Spring Boot 后端]
    App -->|业务元数据| DB[(MySQL)]
    App -->|登录会话| Redis[(Redis 兼容服务)]
    App -->|写入和读取文件| FS[服务器媒体目录]
    QtA[Qt 展示端 A] -->|已发布 JSON 和媒体 GET| App
    QtB[Qt 展示端 B] -->|已发布 JSON 和媒体 GET| App
    Phone[手机 QtCam] -->|RTMP| Relay[MediaMTX]
    Relay -->|HTTP 检查直播授权| App
    App -->|短期播放凭据| Redis
    Relay -->|RTSP 回环| QtA
    Relay -->|RTSP 回环| QtB
```

## 目录与职责

| 路径 | 职责 |
| --- | --- |
| `server/backend` | RuoYi 多模块 Maven 工程。`ruoyi-admin` 是启动、Controller 与 Web 入口，`ruoyi-framework` 管认证、拦截器及设置，`ruoyi-system` 放系统服务及 Mapper，`ruoyi-common` 放通用类型和工具，`ruoyi-quartz` 和 `ruoyi-generator` 提供任务与生成器。 |
| `server/web-admin` | 官方 Vue 3 / Element Plus / Vite 管理端。在 `src/views/media/` 和 `src/api/media/` 扩展。 |
| `qt-client` | `ruoyi-notice-probe` 用于排查 Phase 1 连通性。`multimedia-display` 用 Qt Widgets、Network 和 Multimedia 展示文字、图片和视频。`PublicationApi` 处理登录、发布清单、下载和缓存，`DisplayWindow` 处理定时同步及选择项，`VideoPanel` 管理视频播放。 |
| `docs` | 项目来源、需求、设计、实施路线和验证记录。 |
| `.local` | 本机数据库、缓存实例配置、上传目录、密钥、日志、构建与验证产物。 |

Phase 2 先在现有 Maven 模块下使用独立的 `media` 包及 Mapper。Controller 负责参数验证、业务权限和响应，Service 管发布状态变更，Mapper 处理查询和原子版本更新。前端保留若依菜单与权限机制，可用代码生成器参考 CRUD 骨架，业务状态和媒体校验需结合流程实现。

## 数据与同步

直播与图片、MP4 共用发布状态、目标终端和版本控制。手机使用 Larix 向本机 MediaMTX 推流。Qt 从已授权快照更新短期播放凭据，新直播自动选中并从中继拉流。媒体数据只经过中继和播放器。Qt 在撤销或改投后释放 RTSP 连接，手机可继续向中继推流。[直播接口](API_SPEC.md#单路手机直播)

1. 管理人员提交文字或文件。上传先完整写入独立媒体目录，在校验通过后分配不可变资源 ID，数据库保存媒体类型、大小和存储键。只有可读取的资源才能用于发布。
2. 发布内容记录包含 ID、标题、类型、纯文本或资源 ID、状态、版本、创建时间、修改时间及发布时间。发布、修改及撤销时原子更新版本，已发布列表默认按发布时间倒序、ID 降序。
3. 客户端由 `PublicationApi` 用一个 `QNetworkAccessManager` 发异步请求，信号槽接收应答。同步使用单次定时器，等当前请求结束再计时。手动刷新也复用正在进行的请求状态。
4. `DisplayWindow` 只应用符合协议的成功快照。同一 ID 与版本保留现有界面。某条记录缺席代表要移除相应展示。失败时保留最近有效快照并标记过期，恢复后的首轮成功请求重新对账。
5. 图片按需下载并解码，在内存中缓存。视频分块写入临时文件，校验下载字节数后缓存文件并开始播放。同一资源 ID 在轮询和编辑标题或说明时沿用当前媒体。切回条目时先按资源 ID 查询当前进程的缓存。
6. `QMediaPlayer` 播放本地临时文件，`QAudioOutput` 提供音频输出，`QVideoSink` 把解码帧交给 Qt 界面按比例绘制。切换条目会取消未完成的下载并清理当前画面和播放状态。最新成功快照移除某个资源时清除其缓存。展示会话失效时清除该进程的全部媒体缓存。[Qt Multimedia 6.9](https://doc.qt.io/archives/qt-6.9/qtmultimedia-index.html) · [Qt 网络访问管理器](https://doc.qt.io/qt-6/qnetworkaccessmanager.html)

## 权限与文件边界

- 后台沿用若依登录、角色与权限。管理列表、上传、修改、发布和撤销分别校验权限。展示列表与文件接口需要 `media:display:read`，供专用展示角色使用。
- 项目媒体在独立目录保存。根据资源 ID 查库，并检查有已发布条目引用该资源后再向展示端发放；撤销后结束相关展示，并在服务器侧拒绝后续媒体请求。
- 服务限制扩展名、内容类型、文件大小并生成存储名。服务端不以客户端传入路径打开文件。管理界面和 Qt 将内容作为纯文本。参考 [OWASP 文件上传指南](https://cheatsheetseries.owasp.org/cheatsheets/File_Upload_Cheat_Sheet.html)。
- 开发主机限定回环，局域网真机联调采用受限网段并配置 HTTPS。MySQL 与 Redis 留在服务端主机，Qt 请求同一 API 源并保留证书校验。

## 从大屏到现场画面

```mermaid
flowchart LR
    Web[若依监控大屏] -->|设定温度和目标终端| Sensor[模拟温度计]
    Sensor -->|每秒发布温度| Broker[Aedes MQTT]
    Broker -->|订阅回调| Rule[若依温度规则]
    Rule -->|记录事件与发布状态| DB[(MySQL)]
    DB --> API[若依展示接口]
    Qt[指定 Qt 终端] -->|每 3 秒请求| API
    API -->|可见通知和直播票据| Qt
    Source[手机 Larix 或测试图] -->|RTMP| Relay[MediaMTX]
    Relay -->|RTSP| Qt
    Relay -->|RTSP| Preview[后端 FFmpeg 预览]
    Preview -->|仅告警期间按需返回 JPEG| Web
    Web -->|每秒刷新状态和趋势| Rule
```

模拟温度计与订阅端各用一个 Paho 客户端，运行在同一个 Java 服务里。只有订阅端收到有效样本才会触发规则。模拟器不会发送视频，也没有直接修改 Qt 窗口的接口。

以二号展厅为例，温度从 26℃ 升到 55℃，后台在一个事务里打开告警并发布一条定向直播。二号在下次轮询时看到这条新直播，拿票据向中继拉流。一号仍只看到原列表。温度回到 47℃ 时保持告警，降到 40℃ 时只撤销自动通知。Qt 用原来的列表同步逻辑结束展示，手机是否继续推流由操作者决定。

大屏上的“告警中”表示后台已触发规则，终端标题来自 Qt 心跳。实际视频是否可见，还取决于推流端、中继和解码是否正常。网页预览与 Qt 分开拉流，关闭网页不会结束模拟或关闭 Qt。

### 告警期间如何确定展示内容

服务端按终端范围过滤后，在通知列表中标注 `alarm`。Qt 从每次成功同步的列表中优先选择告警，锁定通知列表。告警消失时，先选仍在发布的最新普通直播。若没有普通直播，按本次登录中最后选中的非直播通知 ID 恢复。通知已撤销或改投时使用当前列表首项，列表为空时显示空状态。普通直播之间仍使用原来的新增或重新发布切换逻辑。

手机只有一路，切换告警与普通直播时允许沿用同一 RTSP 连接。标题、提示、心跳与下次重连的票据按当前通知更新。
