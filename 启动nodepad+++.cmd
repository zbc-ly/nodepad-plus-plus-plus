@echo off
setlocal
if exist "%~dp0release\latest\nodepad+++.exe" (
  start "" "%~dp0release\latest\nodepad+++.exe"
  exit /b 0
)
if exist "%~dp0release\0.19.2-native\nodepad+++.exe" (
  start "" "%~dp0release\0.19.2-native\nodepad+++.exe"
  exit /b 0
)
echo nodepad+++ executable was not found in the release folder.
echo Build with: powershell -ExecutionPolicy Bypass -File scripts\build-native.ps1 -Package
pause
exit /b 1
