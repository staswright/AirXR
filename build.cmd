@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if /i "%~1"=="panel" goto panel
if /i "%~1"=="pose" goto compiler
if not "%~1"=="" (
    echo Usage: build.cmd [panel^|pose]
    exit /b 1
)

:compiler
set "VS="
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" goto missing
for /f "usebackq tokens=*" %%d in (`"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%d"
if not defined VS goto missing
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set "opts=/nologo /std:c++17 /EHsc /O2 /MT /W4 /utf-8 /I. /Isrc\native /Fo:build\"
cl %opts% tools\pose.cpp /Fe:build\pose.exe || exit /b 1
if /i "%~1"=="pose" exit /b 0

if not exist xrealair\bin\win64 mkdir xrealair\bin\win64
set "libs=user32.lib cfgmgr32.lib hid.lib"
cl %opts% /LD src\native\driver.cpp /Fe:xrealair\bin\win64\driver_xrealair.dll /link /IMPLIB:build\driver.lib %libs% || exit /b 1
cl %opts% tools\probe.cpp /Fe:air-check.exe /link %libs% || exit /b 1
air-check.exe --test || exit /b 1
cl %opts% /LD src\native\bridge.cpp /Fe:AirBridge.dll /link /IMPLIB:build\bridge.lib %libs% || exit /b 1

:panel
set "fx=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319"
set "cs=/nologo /platform:x64 /codepage:65001"
"%fx%\csc.exe" %cs% /target:winexe /out:AirRuntime.exe src\app\RuntimeGuard.cs || exit /b 1
"%fx%\csc.exe" %cs% /out:TestRuntime.exe tools\TestRuntime.cs src\app\RuntimeSession.cs || exit /b 1
"%fx%\csc.exe" %cs% /target:winexe /out:"Air XR.exe" /resource:src\app\Air.xaml,Air.xaml /lib:"%fx%\WPF" /r:WindowsBase.dll,PresentationCore.dll,PresentationFramework.dll,System.Xaml.dll,System.Web.Extensions.dll src\app\Air.cs src\app\RuntimeSession.cs || exit /b 1
if not exist AirBridge.dll (
    echo Run the full build first to create AirBridge.dll.
    exit /b 1
)
start "" /wait "Air XR.exe" --test
if errorlevel 1 (
    if exist build\panel-error.txt type build\panel-error.txt
    exit /b 1
)
echo PASS: Air XR panel, recenter and telemetry
exit /b 0

:missing
echo Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.
exit /b 1
