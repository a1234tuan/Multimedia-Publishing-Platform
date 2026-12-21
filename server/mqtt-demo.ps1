param([switch]$Stop)
$ErrorActionPreference = 'Stop'
$dir = Join-Path (Resolve-Path "$PSScriptRoot/..").Path '.local/iot'
$script = (Resolve-Path "$PSScriptRoot/mqtt/broker.mjs").Path
$pidFile = Join-Path $dir 'broker.pid'
if (Test-Path -LiteralPath $pidFile) {
    $brokerId = [int](Get-Content -LiteralPath $pidFile -Raw)
    $proc = Get-CimInstance Win32_Process -Filter "ProcessId=$brokerId"
    if ($proc -and $proc.Name -eq 'node.exe' -and $proc.CommandLine.Contains($script)) {
        if ($Stop) {
            Stop-Process -Id $brokerId
            Remove-Item -LiteralPath $pidFile
        }
        return
    }
}
if ($Stop) { return }
if (Get-NetTCPConnection -LocalPort 18883 -State Listen -ErrorAction SilentlyContinue) {
    throw 'MQTT port 18883 is in use by another program.'
}
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$broker = Start-Process -FilePath (Get-Command node.exe).Source -ArgumentList ('"' + $script + '"') -WindowStyle Hidden -PassThru -RedirectStandardOutput "$dir/broker.log" -RedirectStandardError "$dir/broker-error.log"
if ($broker.WaitForExit(1000)) { throw 'MQTT startup failed. Check .local/iot/broker-error.log and run npm ci --prefix server/mqtt.' }
Set-Content -LiteralPath $pidFile -Value $broker.Id -Encoding ascii
Write-Host 'MQTT 127.0.0.1:18883'
