@echo off
setlocal

set "PANEL_DIR=%~dp0"
set "ROOT_DIR=%PANEL_DIR%..\.."
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
set "FX=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319"
set "WPF=%FX%\WPF"
set "OUT_DIR=%PANEL_DIR%bin"
set "OUT=%OUT_DIR%\AimbotControlPanel.exe"
set "RUNTIME_RESOURCE=%ROOT_DIR%\cVersion\build\AI_Aimbot_CPP.exe"
if not exist "%RUNTIME_RESOURCE%" set "RUNTIME_RESOURCE=%ROOT_DIR%\cVersion\build_codex\AI_Aimbot_CPP.exe"
set "RESOURCE_ARG="
if exist "%RUNTIME_RESOURCE%" set "RESOURCE_ARG=/resource:%RUNTIME_RESOURCE%,AimbotControlPanel.Resources.AI_Aimbot_CPP.exe"

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

"%CSC%" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+ /out:"%OUT%" ^
    %RESOURCE_ARG% ^
    /reference:"%WPF%\PresentationCore.dll" ^
    /reference:"%WPF%\PresentationFramework.dll" ^
    /reference:"%WPF%\WindowsBase.dll" ^
    /reference:"%FX%\System.Xaml.dll" ^
    /reference:"%FX%\System.Core.dll" ^
    "%PANEL_DIR%src\Program.cs" ^
    "%PANEL_DIR%src\MainWindow.cs" ^
    "%PANEL_DIR%src\AimbotConfig.cs" ^
    "%PANEL_DIR%src\AppPaths.cs" ^
    "%PANEL_DIR%src\IniDocument.cs" ^
    "%PANEL_DIR%src\EmbeddedRuntime.cs" ^
    "%PANEL_DIR%src\ModelScanner.cs" ^
    "%PANEL_DIR%src\ParameterHelp.cs" ^
    "%PANEL_DIR%src\RuntimeLogPaths.cs" ^
    "%PANEL_DIR%src\RuntimeLauncher.cs" ^
    "%PANEL_DIR%src\RuntimeProcessController.cs" ^
    "%PANEL_DIR%src\RuntimeStatusInspector.cs" ^
    "%PANEL_DIR%src\UiText.cs"

if errorlevel 1 exit /b %ERRORLEVEL%

if exist "%RUNTIME_RESOURCE%" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%PANEL_DIR%verify_embedded_runtime.ps1" -PanelExe "%OUT%" -RuntimeExe "%RUNTIME_RESOURCE%"
    exit /b %ERRORLEVEL%
)

exit /b 0
