# Build the release APK, install it on the connected phone over adb and start the app.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "$env:ProgramFiles\Android\Android Studio\jbr" }
.\gradlew.bat assembleRelease -q
if ($LASTEXITCODE) { exit $LASTEXITCODE }
adb install -r app\build\outputs\apk\release\app-release.apk
if ($LASTEXITCODE) { exit $LASTEXITCODE }
adb shell am start -n com.dukered.webcam/.MainActivity
