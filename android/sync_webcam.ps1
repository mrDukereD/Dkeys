# Refresh the bundled WebCam app (sources + webcam.apk) from the working project.
#   .\android\sync_webcam.ps1 -Src <path to the working WebCam project> [-Build]   (or set $env:WEBCAM_SRC)
# Copies the git-tracked files of the project into android\WebCam and the release APK to android\webcam.apk.
param([string]$Src = $env:WEBCAM_SRC, [switch]$Build)
$ErrorActionPreference = 'Stop'
if (-not $Src) { throw 'Specify -Src (the working WebCam project folder) or set $env:WEBCAM_SRC' }
$dst = Join-Path $PSScriptRoot 'WebCam'
if ($Build) {
    if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "$env:ProgramFiles\Android\Android Studio\jbr" }
    Push-Location $Src; try { .\gradlew.bat assembleRelease -q; if ($LASTEXITCODE) { exit $LASTEXITCODE } } finally { Pop-Location }
}
Push-Location $Src
try { $files = git ls-files } finally { Pop-Location }
foreach ($f in $files) {
    $to = Join-Path $dst $f
    New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
    Copy-Item (Join-Path $Src $f) $to -Force
}
Copy-Item (Join-Path $Src 'app\build\outputs\apk\release\app-release.apk') (Join-Path $PSScriptRoot 'webcam.apk') -Force
Write-Host "Synced $($files.Count) files and webcam.apk"
