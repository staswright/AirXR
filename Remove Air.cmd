@echo off
"%ProgramFiles(x86)%\Steam\steamapps\common\SteamVR\bin\win64\vrpathreg.exe" removedriver "%~dp0xrealair"
if errorlevel 1 (echo Removal failed.) else (echo Removed Air registration.)
pause
