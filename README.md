# 基于 RuoYi 与 Qt/C++ 的多媒体信息发布与同步平台

若依管理后台负责创建、编辑和发布内容，Qt 展示端通过服务端同步文字、图片、MP4 和手机直播。监控大屏可以模拟温度上报，在高温时自动让指定终端切入直播。进度见 [PROGRESS.md](docs/PROGRESS.md)。

## 演示温度告警与视频联动

1. 电脑连接手机热点，双击本机 `.local/一键启动演示服务.bat`。打开两个 `.local/display/multimedia-display.exe`，分别用“1号展厅终端”和“2号展厅终端”登录。建议先让两个窗口播放同一条普通 MP4。
2. 准备一路画面。用手机时，在 Larix 核对启动窗口里显示的 QtCam 地址并开始推流。用动态测试图时，保持手机停推，双击 [启动动态测试图](server/启动动态测试图.bat)，保留窗口，按 Q 结束，最长运行 10 分钟。两种方式共用同一路中继。
3. 管理员进入 **信息发布 → [监控大屏](http://127.0.0.1:5173/media/monitor)**。旧页面看不到新菜单时重新登录。检查“MQTT 已连接”，选择在线的 **2号展厅终端**。点“正常 26°”和“开始模拟”，等左侧显示 26℃。已经运行时可直接调温，换终端前先停止模拟。
4. 点“高温 55°”。等一轮采样和 Qt 同步，查看二号切入直播、一号保持原内容，大屏显示告警和现场预览。无需再去“通知管理”手动发布直播。若没有画面，先核对手机或测试图是否正在推流。
5. 把温度拉回 47℃，同一条告警继续生效。点“恢复 40°”，自动直播撤销。二号优先播放仍对它发布的普通直播，没有普通直播时恢复先前选中的内容。最后点“停止模拟”，再单独停止推流。关闭大屏标签页只会停止网页刷新，模拟器仍在后端运行。

**验证告警优先级**　先给一号发布普通直播，二号手动选择一条非首行的 MP4。向二号模拟高温后，把一号的普通直播改投二号。二号应保持红色“高温告警 · 画面锁定”，点击列表也不能切走。降到 40℃ 后应切到普通直播，再撤销普通直播，检查能否回到刚才选中的 MP4。两条直播共用 QtCam，请看标题和红色标记判断切换结果。恢复的是通知选择，视频从头播放。

**新环境部署**　在 Phase 5 之后先执行 [温度告警迁移](server/backend/sql/phase6_temperature.sql)，再运行新版后端。普通通知查询也用到了新列 `auto_source`。从仓库根目录执行 `npm.cmd ci --prefix server/mqtt`（Node ≥ 22.19），再执行 `.\server\mqtt-demo.ps1`。首次运行会在 `.local/iot/mqtt.properties` 生成本机配置，启动 Java 时工作目录应为仓库根目录。先启动过 Java 的话需要重启一次。关闭 MQTT 使用 `.\server\mqtt-demo.ps1 -Stop`。本机的一键启停脚本已接好这两步。

Qt 播放沿用原有直播组件。网页的低帧率预览与测试图依赖 PATH 中的 `ffmpeg.exe`。目前仅支持同机演示、一个模拟温度计和一路 QtCam。实现与验收记录见 [架构](docs/ARCHITECTURE.md) 和 [测试计划](docs/TEST_PLAN.md)。

## 手机直播定向发布

1. 手机开热点，电脑连接该热点。本机双击 `.local/一键启动演示服务.bat`，记下窗口中的 Larix QtCam URL。独立预览占用同一组端口，使用正式发布前先关闭预览。
2. 安卓 Larix Broadcaster 选择 QtCam，仅推 H.264 视频。核对连接地址为 `rtmp://<电脑 WLAN IPv4>:1935/live/phone`，点红键开始推流。
3. 在同一台电脑上打开两个新版 `.local/display/multimedia-display.exe`，登录前给两个窗口填不同终端名。进入若依“信息发布 → 终端监控”，检查有两条在线记录。
4. 打开 [通知管理](http://127.0.0.1:5173/media/publication)，选“新建通知 → 直播”，填写标题并选择目标终端，保存草稿。点击该行“发布”，目标客户端在下次同步时自动切到直播。手机尚未推流时会等待重连。
5. 编辑发布范围可切换到另一台或改成广播。点击“撤销发布”让相应终端在下一次成功同步时停播。结束采集还要在手机点停止推流。

本地演示使用一个固定的手机源。新环境需要完成 [终端迁移](server/backend/sql/phase5_terminal_targeting.sql)，把 Windows 版 [MediaMTX](https://github.com/bluenviron/mediamtx/releases/tag/v1.22.1) 的 `mediamtx.exe` 放入 `.local/live/`。在项目根目录运行 `.\server\live-relay.ps1` 启动中继，传入 `-Stop` 停止。热点地址变化后重跑脚本并更新 Larix 的 URL。RTSP 只向同机客户端开放。

## 亲手演示 MP4 发布

1. 打开 [若依通知管理](http://127.0.0.1:5173/media/publication)，点“新建通知”，把类型选为“视频”。
2. 填标题，选一个不超过 100 MiB 的 MP4，再点“保存草稿”。建议使用 H.264 视频。有其他通知正显示时，在 Qt 列表里点选这条视频。
3. 点击这一行的“发布”。Qt 会在下一轮同步后列出通知，下载完成后自动播放。观察播放秒数增加。
4. **趁视频仍在播放**，点同一行的“撤销发布”。下一次同步后 Qt 会停播并移除标题和画面，网页上的条目回到草稿。

本机复现可使用 `.local/video-demo.mp4`，这是一分钟的 H.264/AAC 测试片，音轨为静音。

## 亲手演示图片发布

1. 打开 [若依通知管理](http://127.0.0.1:5173/media/publication)，点击“新建通知”，把类型选为“图片”。管理员账号与登录步骤同下方文字演示。
2. 填写标题，按需填写图片说明，选一张不超过 8 MiB 的 PNG 或 JPEG。可先浏览本地预览。
3. 点击“保存草稿”上传文件。Qt 展示端仍看不到这条通知。
4. 点击这行的“发布”，等约 3 秒。列表出现通知，首次取图完成后会显示图片。已有其他通知时，从 Qt 列表点选该图片通知。
5. 点击同一行的“撤销发布”，再等一次同步。该通知和正在显示的图片会移除，后台留有草稿。

## 亲手演示文字发布

1. 打开 [若依通知管理](http://127.0.0.1:5173/media/publication)，使用管理员账号登录。当前本机账号记录在 `.local/demo-accounts.json`，使用 `admin` 和 `adminPassword`。
2. 打开 `.local/display/multimedia-display.exe`，在本机安装目录的演示中使用 `display_probe` 和 `displayPassword`，填写 Qt 窗口上的验证码。窗口显示“已同步”时就可以开始。
3. 点“新建通知”，填写自己的标题和正文，再点“保存草稿”。Qt 列表中此时没有这条通知。
4. 在对应行点“发布”，等约 3 秒，Qt 窗口出现标题与正文。也可以点“立即同步”。
5. 点同一行“撤销发布”，再等约 3 秒，该通知会从 Qt 列表移除，后台相应条目会回到草稿。

## 双客户端和缓存演示

1. 打开两个 `multimedia-display.exe` 窗口，分别使用展示账号登录同一个服务端，等两个窗口都显示“已同步”。
2. 在若依后台发布文字、图片和 MP4 通知。等一轮同步，两个窗口都会列出三条通知。分别点选图片和视频，确认首次加载完成。
3. 在每个窗口从图片切到视频，再切回图片和视频。每个窗口复用自己已下载的资源，视频从头播放。
4. 保持两个窗口都在播放，回到后台点“撤销发布”。两个窗口会在下一轮成功同步后停播并移除视频。这次发布对应的客户端缓存也会清理。

图片缓存存在客户端内存中，视频缓存是客户端临时文件。缓存按窗口所属的进程和当前登录会话保留。

## 本机快速开始

当前验证使用 Windows 11、JDK 17、Maven 3.9.16、Node 24、npm 11、MySQL 8.0、Memurai（Redis 兼容）、Qt 6.9.1 MinGW 64 位及 CMake/Ninja。已有实例正常时直接打开 [若依后台](http://127.0.0.1:5173/)。

| 组件 | 开发地址 |
| --- | --- |
| 若依 Web | `http://127.0.0.1:5173` |
| 若依 API | `http://127.0.0.1:8080` |
| 项目 MySQL | `127.0.0.1:13306` |
| 项目 Memurai | `127.0.0.1:16379` |
| MQTT（Aedes） | `127.0.0.1:18883` |
| MediaMTX | 手机向电脑 WLAN 地址的 1935 端口推流，Qt 从 `127.0.0.1:8554` 拉流 |

### 在 MySQL Workbench 查看项目表

当前 Windows 电脑的 Workbench 已保存 **Multimedia Publish - Read Only**。它使用 `127.0.0.1:13306`、数据库 `multimedia_publish` 和只读账号 `multimedia_viewer`。连接后展开 **SCHEMAS → multimedia_publish → Tables**。`media_publication` 保存通知与发布状态，`media_asset` 保存图片等资源的登记信息，`sys_` 开头的表主要由若依使用。

重启电脑后，可双击桌面的 **多媒体发布数据库** 快捷方式启动项目 MySQL 并打开该 Workbench 连接。Windows 上原有的 `localhost:3306` 连接指向系统 MySQL。

### 启动依赖与若依

初始化时已为当前工作目录准备了被 Git 忽略的 `.local/mysql`、`.local/memurai.conf` 和 `.local/ruoyi-local.properties`。重启后，如端口空闲，在独立 PowerShell 窗口中从项目根目录启动对应进程。

```powershell
$mysqlServer = (Get-Command mysqld.exe).Source
$mysqlBase = Split-Path (Split-Path $mysqlServer)
$mysqlData = (Resolve-Path .local/mysql).Path
& $mysqlServer --no-defaults --console "--basedir=$mysqlBase" "--datadir=$mysqlData" --bind-address=127.0.0.1 --port=13306 --mysqlx=OFF --local-infile=OFF
```

```powershell
& 'D:\Memurai\memurai.exe' (Resolve-Path .local/memurai.conf).Path
```

新工作目录可用已有或新建的受密码保护的 MySQL 8.0 和 Redis 兼容实例。新建 `multimedia_publish` 数据库及局限在该库的应用账号，按顺序导入 [若依系统表](server/backend/sql/ry_20261117.sql)、[Quartz 表](server/backend/sql/quartz.sql)、[文字发布迁移](server/backend/sql/phase2_text_publication.sql)、[图片发布迁移](server/backend/sql/phase2_image_publication.sql)、[终端迁移](server/backend/sql/phase5_terminal_targeting.sql) 和 [温度告警迁移](server/backend/sql/phase6_temperature.sql)。把 [本地配置模板](server/ruoyi-local.properties.example) 复制到 `.local/ruoyi-local.properties`，配置实际凭据、一个独立的随机令牌签名密钥与绝对存储路径。`media.storage.root` 指向独立的图片目录，位于 `ruoyi.profile` 及其他公开静态目录之外。新初始化的若依后台按 [官方部署文档](https://doc.ruoyi.vip/ruoyi-vue/document/hjbs.html) 登录后立即更换初始密码，在“系统管理 → 用户管理”创建普通账号，并只分配“信息展示端”角色。

```powershell
$env:JAVA_HOME = 'C:\Program Files\Java\jdk-17.0.19'
$env:Path = "$env:JAVA_HOME\bin;$env:Path"
mvn.cmd -f server/backend/pom.xml -DskipTests package
Copy-Item server/backend/ruoyi-admin/target/ruoyi-admin.jar .local/ruoyi-admin.jar
java -jar .local/ruoyi-admin.jar --spring.config.additional-location=file:./.local/ruoyi-local.properties --springdoc.api-docs.enabled=false --springdoc.swagger-ui.enabled=false
```

重启时先停止当前后端。Windows 上运行副本与 Maven 产物分开，便于在后端运行时重新构建。

在单独的终端中启动前端。

```powershell
Set-Location server/web-admin
npm.cmd ci
npm.cmd run dev
```

本机初始化生成的账号密码在忽略目录 `.local/demo-accounts.json`。浏览器用 `admin` 登录，密码取 `adminPassword`。显示探针使用文件中的展示账号，保留正常验证码和权限校验。日志目录为 `.local/logs`。

### 编译 Qt 客户端

从项目根目录在 PowerShell 执行，把下列路径替换为本机与 Qt ABI 一致的工具链。

```powershell
$qtSdk = 'D:\Qt\6.9.1\mingw_64'
$qtCompiler = 'D:\Qt\Tools\mingw1310_64\bin'
$qtNinja = 'D:\Qt\Tools\Ninja\ninja.exe'
$env:Path = "$qtSdk\bin;$qtCompiler;$env:Path"
cmake -S qt-client -B .local/build-qt -G Ninja "-DCMAKE_PREFIX_PATH=$qtSdk" "-DCMAKE_MAKE_PROGRAM=$qtNinja" "-DCMAKE_CXX_COMPILER=$qtCompiler\g++.exe" -DCMAKE_BUILD_TYPE=Release
cmake --build .local/build-qt
```

运行 `.local/build-qt/multimedia-display.exe` 可打开展示端并登录。本轮回环联调地址为 `http://127.0.0.1:8080`。客户端依赖 Qt Widgets、Network 和 Multimedia，后端接收视频时需要 `ffprobe`。可通过 `media.ffprobe.executable` 指定后端机器上的程序。Windows 版在找到本机媒体播放插件时优先使用 Media Foundation，显式设置 `QT_MEDIA_BACKEND` 可以覆盖这个选择。要准备包含 Qt 播放插件的本机演示目录，先关闭已打开的展示端，然后在上面的 PowerShell 窗口执行。

```powershell
New-Item -ItemType Directory -Path .local/display -Force | Out-Null
Copy-Item .local/build-qt/multimedia-display.exe .local/display/multimedia-display.exe
& "$qtSdk/bin/windeployqt.exe" --release --no-translations .local/display/multimedia-display.exe
```

### 复查 Phase 1 连通性

持有有效展示账号会话的终端设置进程级 `RUOYI_PROBE_TOKEN` 后，运行 `.local/build-qt/ruoyi-notice-probe.exe` 查看标题，或追加 `--once` 做单次命令行验证。以下示例从项目根目录使用正常验证码登录流程。

```powershell
$api = 'http://127.0.0.1:8080'
$challenge = Invoke-RestMethod "$api/captchaImage"
if ($challenge.captchaEnabled) {
    $captchaPath = Join-Path (Resolve-Path .local) 'probe-captcha.png'
    [IO.File]::WriteAllBytes($captchaPath, [Convert]::FromBase64String($challenge.img))
    Invoke-Item $captchaPath
}
$account = Get-Credential -UserName 'display_probe' -Message '输入展示账号密码'
$credentials = @{
    username = $account.UserName
    password = $account.GetNetworkCredential().Password
    uuid = $challenge.uuid
    code = if ($challenge.captchaEnabled) { Read-Host '输入验证码结果' } else { '' }
}
$login = Invoke-RestMethod "$api/login" -Method Post -ContentType application/json -Body ($credentials | ConvertTo-Json)
if ($login.code -ne 200) { throw $login.msg }
try {
    $env:RUOYI_PROBE_TOKEN = $login.token
    & .local/build-qt/ruoyi-notice-probe.exe
} finally {
    Remove-Item Env:RUOYI_PROBE_TOKEN -ErrorAction SilentlyContinue
    $null = Invoke-RestMethod "$api/logout" -Method Post -Headers @{Authorization="Bearer $($login.token)"}
}
```

## 项目接续

从 [AGENTS.md](AGENTS.md)、[项目背景](docs/PROJECT_CONTEXT.md) 和 [进度](docs/PROGRESS.md) 开始。详细资料见 [开发计划](docs/DEVELOPMENT_PLAN.md)、[接口规格](docs/API_SPEC.md) 和 [测试计划](docs/TEST_PLAN.md)。
