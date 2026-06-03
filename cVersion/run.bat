@echo off
setlocal

set "CVER_DIR=%~dp0"
set "ROOT_DIR=%CVER_DIR%.."
set "OPENCV_BIN=D:\opencv\build\x64\vc16\bin"
set "TRT_BIN=D:\TensorRT-10.14.1.48.Windows.win10.cuda-13.0\TensorRT-10.14.1.48\bin"
set "CUDA_BIN=%ROOT_DIR%\.tools\cuda-13.0\toolkit\bin\x64"

set "PATH=%OPENCV_BIN%;%TRT_BIN%;%CUDA_BIN%;%PATH%"

set "EXE=%CVER_DIR%build_codex\AI_Aimbot_CPP.exe"
if not exist "%EXE%" set "EXE=%CVER_DIR%build\AI_Aimbot_CPP.exe"

if not exist "%EXE%" (
    echo AI_Aimbot_CPP.exe not found. Build cVersion first.
    pause
    exit /b 1
)

for %%I in ("%EXE%") do set "EXE_DIR=%%~dpI"
pushd "%EXE_DIR%"
"%EXE%" %*
set "EXIT_CODE=%ERRORLEVEL%"
popd

exit /b %EXIT_CODE%
