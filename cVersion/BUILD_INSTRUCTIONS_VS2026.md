# Visual Studio 2026 Preview 编译指南

由于 VS2026 Preview 环境下 `nvcc/cudafe++` 很容易崩溃（以及 Ninja+cl.exe 默认没有包含路径），本项目采用 **纯 C++（cl.exe）编译** 的方式来保证可编译性：
- 不再编译 `.cu`（避免 `cudafe++` 崩溃）
- TensorRT 推理仍然使用 CUDA Runtime（`cudaMalloc/cudaMemcpy` 等），所以仍需要 CUDA Toolkit

## 1. 准备工作

确保安装了以下组件：
- Visual Studio 2026 Preview
- **MSVC v143 - VS 2022 C++ x64/x86 生成工具 (v14.42)** (在 VS 安装程序的"单个组件"中搜索安装)
- CUDA Toolkit 13.1
- OpenCV (推荐安装在 `D:/opencv/build`)
- TensorRT 10 (推荐解压在 `D:/TensorRT-10...`)
- Ninja (通常随 VS 或 CMake 安装，也可手动安装)

## 2. 编译步骤

### 第一步：启动并配置开发人员命令提示符

打开 CMD 或 PowerShell，运行以下命令来激活 **14.42** 工具集环境：

```cmd
"C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x64 -vcvars_ver=14.42
```

*注意：如果您的 VS 安装路径不同，请相应调整路径。关键是 `-vcvars_ver=14.42` 参数。*

### 第二步：清理旧的编译文件 (如果有)

```cmd
cd E:\Programming\AI-Aimbot\cVersion\build
del CMakeCache.txt
rmdir /s /q CMakeFiles
```

### 第三步：配置 CMake

使用 `Ninja` 生成器，并指定 OpenCV 和 TensorRT 的路径（推荐从 `cVersion/` 目录执行）：

```cmd
cd E:\Programming\AI-Aimbot\cVersion
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    -DOpenCV_DIR="D:/opencv/build" ^
    -DTRT_INCLUDE_DIR="D:/TensorRT-10.14.1.48.Windows.win10.cuda-13.0/TensorRT-10.14.1.48/include" ^
    -DTRT_LIB_DIR="D:/TensorRT-10.14.1.48.Windows.win10.cuda-13.0/TensorRT-10.14.1.48/lib"
```

*(如果是一行执行，请去掉 `^` 并保证都在一行内)*

### 第四步：编译

```cmd
cmake --build build -j
```

### 第五步：运行

```cmd
cd build
.\run.bat
```

## 常见错误

- **`fatal error C1083: 无法打开包括文件: “windows.h”/“vector”/“iostream”`**
  - 原因：没有先执行 `vcvarsall.bat` 初始化 MSVC 环境（Ninja+cl.exe 不会自动设置包含路径）。
  - 解决：回到第 1 步，先运行 `vcvarsall.bat ...`，再重新 `cmake` 和 `cmake --build`。

- **`fatal error C1189: #error: -- unsupported Microsoft Visual Studio version!`**
  - 原因：未正确激活 14.42 工具集。请重新执行第一步。

- **`nvcc error : 'cudafe++' died with status 0xC0000005`**
  - 说明：这是旧版 `.cu`（nvcc 编译）路径会遇到的问题。当前工程已默认改为纯 C++ 编译来规避它。

- **`FindOpenCV.cmake not found`**
  - 原因：CMake 找不到 OpenCV。请在 `cmake` 命令中正确指定 `-DOpenCV_DIR="..."`。
