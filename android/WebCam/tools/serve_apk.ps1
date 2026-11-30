# Put a fresh release APK into dist\ and serve it over HTTP so a device without adb (an old tablet) can download it.
#   .\tools\serve_apk.ps1            build + copy + start `python -m http.server 8000` in the background, print the URL
#   .\tools\serve_apk.ps1 -NoBuild   copy the last built APK without building
#   .\tools\serve_apk.ps1 -Stop      stop the server (by the PID saved in dist\server.pid, never by name)
param([switch]$NoBuild, [switch]$Stop, [int]$Port = 8000)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$dist = Join-Path $root 'dist'
$pidFile = Join-Path $dist 'server.pid'

function Stop-Server {
    if (Test-Path $pidFile) {
        $id = [int](Get-Content $pidFile)
        $p = Get-Process -Id $id -ErrorAction SilentlyContinue
        if ($p -and $p.ProcessName -like 'python*') { Stop-Process -Id $id; Write-Host "Server stopped (PID $id)" }
        else { Write-Host "PID $id is not a running python, nothing to stop" }
        Remove-Item $pidFile
    } else { Write-Host 'No server.pid: nothing to stop' }
}

if ($Stop) { Stop-Server; return }

if (-not $NoBuild) {
    if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "$env:ProgramFiles\Android\Android Studio\jbr" }
    Push-Location $root
    try { .\gradlew.bat assembleRelease -q; if ($LASTEXITCODE) { exit $LASTEXITCODE } } finally { Pop-Location }
}
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item (Join-Path $root 'app\build\outputs\apk\release\app-release.apk') (Join-Path $dist 'webcam.apk') -Force

if (Test-Path $pidFile) { Stop-Server }  # restart cleanly
$py = (Get-Command python).Source
$proc = Start-Process -FilePath $py -ArgumentList '-m', 'http.server', $Port, '--directory', $dist -WindowStyle Hidden -PassThru
$proc.Id | Set-Content $pidFile

$ips = Get-NetIPAddress -AddressFamily IPv4 | Where-Object { $_.IPAddress -like '192.168.*' -or $_.IPAddress -like '10.*' -or $_.IPAddress -like '172.1[6-9].*' -or $_.IPAddress -like '172.2?.*' } |
    Select-Object -ExpandProperty IPAddress
Write-Host "APK: $((Get-Item (Join-Path $dist 'webcam.apk')).Length) bytes, server PID $($proc.Id)"
foreach ($ip in $ips) { Write-Host "Open on the tablet:  http://${ip}:$Port/webcam.apk" }
Write-Host 'Stop: .\tools\serve_apk.ps1 -Stop   (if the tablet cannot connect: allow python in the Windows firewall for the private network)'
