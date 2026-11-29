@echo off
rem build_vcam.cmd: собирает dkvcam.dll и vcamtest.exe в obj\vcam\ (MSVC, без CRT). Права администратора не нужны.
rem Если Frame Server держит DLL (файл занят): остановить vcamtest, затем от администратора  net stop FrameServer
setlocal
set "VCV="
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCV=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCV (echo Visual Studio C++ tools not found & exit /b 1)
call "%VCV%" >nul 2>&1 || exit /b 1
cd /d "%~dp0.."
if not exist obj\vcam mkdir obj\vcam
set "OUT=%OBJ_OUT%"
if not defined OUT set "OUT=obj\vcam"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /utf-8 /O1 /Os /GS- /Gs1048576 /GR- /W3 /Zl /LD /Fo:"%OUT%\\" /Fe:"%OUT%\dkvcam.dll" vcam\dkvcam.cpp ^
  /link /DLL /ENTRY:DllMain /DEF:vcam\dkvcam.def /OPT:REF /OPT:ICF /FILEALIGN:512 /MERGE:.rdata=.text /NOLOGO ^
  mfplat.lib mfuuid.lib mf.lib mfsensorgroup.lib ole32.lib uuid.lib advapi32.lib kernel32.lib user32.lib || exit /b 1
cl /nologo /utf-8 /O1 /Os /GS- /Gs1048576 /GR- /W3 /Zl /Fo:"%OUT%\\" /Fe:"%OUT%\vcamtest.exe" vcam\vcamtest.cpp ^
  /link /SUBSYSTEM:CONSOLE /ENTRY:start /OPT:REF /OPT:ICF /FILEALIGN:512 /MERGE:.rdata=.text /NOLOGO ^
  mfplat.lib mf.lib mfsensorgroup.lib ole32.lib uuid.lib shell32.lib kernel32.lib user32.lib || exit /b 1
for %%f in ("%OUT%\dkvcam.dll" "%OUT%\vcamtest.exe") do echo built %%~nxf  %%~zf bytes
