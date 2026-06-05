@echo off
setlocal

set "PANEL_DIR=%~dp0"
for %%I in ("%PANEL_DIR%..\..") do set "ROOT_DIR=%%~fI"

set "VSDEVCMD=C:\BuildTools\Common7\Tools\VsDevCmd.bat"
set "CMAKE_EXE=C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE_EXE%" set "CMAKE_EXE=cmake"

if exist "%VSDEVCMD%" (
    call "%VSDEVCMD%" -arch=amd64 -host_arch=amd64
)

echo [1/6] Building C++ runtime and control tests
"%CMAKE_EXE%" --build "%ROOT_DIR%\cVersion\build" --clean-first --target ControlAlgorithmTests ControlRuntimeTests AI_Aimbot_CPP
if errorlevel 1 exit /b %ERRORLEVEL%

echo [2/6] Running C++ control tests
"%ROOT_DIR%\cVersion\build\ControlAlgorithmTests.exe"
if errorlevel 1 exit /b %ERRORLEVEL%
"%ROOT_DIR%\cVersion\build\ControlRuntimeTests.exe"
if errorlevel 1 exit /b %ERRORLEVEL%

echo [3/6] Syncing runtime to build_codex
if not exist "%ROOT_DIR%\cVersion\build_codex" mkdir "%ROOT_DIR%\cVersion\build_codex"
copy /Y "%ROOT_DIR%\cVersion\build\AI_Aimbot_CPP.exe" "%ROOT_DIR%\cVersion\build_codex\AI_Aimbot_CPP.exe" >NUL
if errorlevel 1 exit /b %ERRORLEVEL%

echo [4/6] Building desktop control panel
call "%PANEL_DIR%build.bat"
if errorlevel 1 exit /b %ERRORLEVEL%

echo [5/6] Running desktop tests
call "%PANEL_DIR%build_tests.bat"
if errorlevel 1 exit /b %ERRORLEVEL%

echo [6/6] Verifying embedded runtime hash
powershell -NoProfile -ExecutionPolicy Bypass -File "%PANEL_DIR%verify_embedded_runtime.ps1" -PanelExe "%PANEL_DIR%bin\AimbotControlPanel.exe" -RuntimeExe "%ROOT_DIR%\cVersion\build\AI_Aimbot_CPP.exe"
if errorlevel 1 exit /b %ERRORLEVEL%

echo [OK] Unified build completed.
exit /b 0
