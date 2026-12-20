param(
    [string]$InterfaceAlias = 'WLAN',
    [switch]$Stop
)

$ErrorActionPreference = 'Stop'
$dir = (Resolve-Path "$PSScriptRoot/../.local/live").Path
$exe = (Resolve-Path "$dir/mediamtx.exe").Path
$config = "$dir/publication.yml"
$pidFile = "$dir/publication.pid"
$running = $null
if (Test-Path -LiteralPath $pidFile) {
    $relayId = [int](Get-Content -LiteralPath $pidFile -Raw)
    $running = Get-CimInstance Win32_Process -Filter "ProcessId=$relayId"
    if ($running -and ($running.ExecutablePath -ne $exe -or $running.CommandLine -notmatch 'publication\.yml')) {
        $running = $null
    }
}
if ($Stop) {
    if ($running) { Stop-Process -Id $running.ProcessId }
    Remove-Item -LiteralPath $pidFile -ErrorAction SilentlyContinue
    return
}

$wifi = Get-NetIPConfiguration -InterfaceAlias $InterfaceAlias
$pc = $wifi.IPv4Address.IPAddress
$phone = $wifi.IPv4DefaultGateway.NextHop
if (@($pc).Count -ne 1 -or @($phone).Count -ne 1 -or !$pc -or !$phone) {
    throw 'Connect to the phone hotspot and check the WLAN adapter.'
}
$settings = @"
rtspAddress: 127.0.0.1:8554
rtspTransports: [tcp]
rtmpAddress: ${pc}:1935
hls: false
webrtc: false
srt: false
moq: false
authMethod: http
authHTTPAddress: "http://127.0.0.1:8080/api/display/live/authorize?phone=$phone&pc=$pc"
paths:
  live/phone:
    overridePublisher: false
"@
if ($running -and (Get-Content -Raw -LiteralPath $config).Trim() -ne $settings.Trim()) {
    $old = Get-Process -Id $running.ProcessId
    Stop-Process -InputObject $old
    $old.WaitForExit()
    $running = $null
}
if (!$running) {
    if (Get-NetTCPConnection -State Listen -LocalPort 1935,8554 -ErrorAction SilentlyContinue) {
        throw 'Close the standalone live preview or other listener on ports 1935/8554 first.'
    }
    Set-Content -LiteralPath $config -Value $settings -Encoding ascii
    $relay = Start-Process -FilePath $exe -ArgumentList 'publication.yml' -WorkingDirectory $dir -WindowStyle Hidden -PassThru -RedirectStandardOutput "$dir/publication.log" -RedirectStandardError "$dir/publication-error.log"
    if ($relay.WaitForExit(900)) { throw 'MediaMTX startup failed. Check .local/live/publication-error.log.' }
    Set-Content -LiteralPath $pidFile -Value $relay.Id -Encoding ascii
}
Write-Host "Larix QtCam URL   rtmp://${pc}:1935/live/phone"
