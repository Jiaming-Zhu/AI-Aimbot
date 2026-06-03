@echo off
setlocal

set "PANEL_DIR=%~dp0"
set "ROOT_DIR=%PANEL_DIR%..\.."
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
set "FX=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319"
set "WPF=%FX%\WPF"
set "OUT_DIR=%PANEL_DIR%bin"
set "OUT=%OUT_DIR%\AimbotControlPanel.Tests.exe"

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

"%CSC%" /nologo /codepage:65001 /target:exe /platform:x64 /out:"%OUT%" ^
    /reference:"%WPF%\PresentationCore.dll" ^
    /reference:"%WPF%\PresentationFramework.dll" ^
    /reference:"%WPF%\WindowsBase.dll" ^
    /reference:"%FX%\System.Xaml.dll" ^
    /reference:"%FX%\System.Core.dll" ^
    "%PANEL_DIR%tests\ConfigTests.cs" ^
    "%PANEL_DIR%src\AimbotConfig.cs" ^
    "%PANEL_DIR%src\AppPaths.cs" ^
    "%PANEL_DIR%src\EmbeddedRuntime.cs" ^
    "%PANEL_DIR%src\IniDocument.cs" ^
    "%PANEL_DIR%src\ModelScanner.cs" ^
    "%PANEL_DIR%src\ParameterHelp.cs" ^
    "%PANEL_DIR%src\RuntimeLogPaths.cs" ^
    "%PANEL_DIR%src\RuntimeLauncher.cs" ^
    "%PANEL_DIR%src\RuntimeProcessController.cs" ^
    "%PANEL_DIR%src\RuntimeStatusInspector.cs" ^
    "%PANEL_DIR%src\UiText.cs"

if errorlevel 1 exit /b 1

"%OUT%"
exit /b %ERRORLEVEL%
