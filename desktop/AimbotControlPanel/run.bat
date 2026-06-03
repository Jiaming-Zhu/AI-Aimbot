@echo off
setlocal

set "PANEL_DIR=%~dp0"
set "EXE=%PANEL_DIR%bin\AimbotControlPanel.exe"

if not exist "%EXE%" (
    call "%PANEL_DIR%build.bat"
    if errorlevel 1 exit /b 1
)

start "" "%EXE%"
