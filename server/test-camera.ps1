# Feed a moving H.264 pattern to the existing local relay. Do not replace a phone publisher.
param([ValidateRange(1,3600)][int]$Seconds = 600)
$ErrorActionPreference = 'Stop'
$dir = (Resolve-Path "$PSScriptRoot/../.local/live").Path
$relayId = [int](Get-Content -LiteralPath "$dir/publication.pid" -Raw)
$relay = Get-CimInstance Win32_Process -Filter "ProcessId=$relayId"
if (!$relay -or $relay.ExecutablePath -ne "$dir\mediamtx.exe" -or $relay.CommandLine -notmatch 'publication\.yml') {
    throw 'Start the project live relay first.'
}
$address = @(Get-NetTCPConnection -OwningProcess $relayId -LocalPort 1935 -State Listen)
if ($address.Count -ne 1 -or $address[0].LocalAddress -in @('0.0.0.0', '::')) {
    throw 'Expected one local RTMP address for the project relay.'
}
$ip = $address[0].LocalAddress
$null = Get-NetIPAddress -IPAddress $ip -AddressFamily IPv4 -ErrorAction Stop
Write-Host "Demo camera: press Q to stop. Automatic stop in $Seconds seconds."
& ffmpeg.exe -hide_banner -loglevel warning -re -f lavfi -i testsrc2=size=640x360:rate=15 -an -c:v libx264 -preset ultrafast -pix_fmt yuv420p -g 15 -tune zerolatency -t $Seconds -f flv -flvflags no_duration_filesize "rtmp://$($ip):1935/live/phone"
if ($LASTEXITCODE -ne 0) { throw 'Cannot publish. Check the relay, the backend and whether the phone is already publishing.' }
