@echo off
setlocal
cd /d "%~dp0"
echo Close SteamVR and other tracking apps first. Checking the glasses...
air-check.exe
if errorlevel 1 (
  echo Check failed. Nothing registered.
  pause
  exit /b 1
)
choice /m "Did the angles follow your head and is the 3840x1080 display your Air"
if errorlevel 2 exit /b 1
"%ProgramFiles(x86)%\Steam\steamapps\common\SteamVR\bin\win64\vrpathreg.exe" adddriver "%~dp0xrealair"
if errorlevel 1 (echo Registration failed.) else (echo Registered. Start SteamVR.)
pause
