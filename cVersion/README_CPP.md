# AI Aimbot - 高性能 C++ 版本

这是一个使用 C++ + TensorRT 的 AI 自瞄程序。

> 说明：为了在 **VS2026 Preview + CUDA 13.x** 环境下稳定编译，本项目当前默认走 **纯 C++（cl.exe）编译** 路线：屏幕捕获与预处理在 CPU 上完成，推理仍使用 TensorRT + CUDA Runtime。

## 性能对比

| 特性 | Python 版本 | C++ 版本 |
|:---|:---|:---|
| **语言** | Python (解释型) | C++ (原生编译) |
| **截图方式** | BetterCam/DXCam (Python 封装) | **DXGI Desktop Duplication** (CPU 可读帧) |
| **推理引擎** | ONNX Runtime (Python API) | **TensorRT** (NVIDIA 专用高性能推理) |
| **数据流** | GPU -> CPU -> GPU (传输瓶颈) | CPU(BGRA) -> GPU(FP16) |
| **端到端延迟** | ~25-40ms | 取决于分辨率与配置 |

## 环境要求

你需要安装以下库，并确保它们在 CMake 或系统 PATH 中配置正确：

1.  **Visual Studio 2022** (安装 "C++ 桌面开发" 组件)
2.  **CUDA Toolkit 13.x** (或适配你显卡的版本)
3.  **TensorRT 10.x** (必须与 CUDA 版本匹配)
4.  **OpenCV 4.x** (Windows 预编译版本)
5.  **NVIDIA 显卡** (推荐 RTX 30xx/40xx 系列)

## 目录结构

```text
cVersion/
├── src/
│   ├── main.cpp          # 程序入口 & 主循环
│   ├── Detector.cpp      # TensorRT 引擎封装类
│   ├── ScreenGrabber.cpp # DXGI 截屏类
│   ├── Preprocess.cpp    # CPU 预处理 (中心裁剪 + CHW)
│   └── InputController.h # 鼠标输入控制
├── build/                # 编译输出目录 (exe, dlls)
│   └── run.bat           # 一键启动脚本
└── CMakeLists.txt        # CMake 构建配置
```

## 安装与编译指南

### ⚠️ VS 2026 Preview 用户请注意
如果你使用的是 Visual Studio 2026 Preview，请**务必**参考 `BUILD_INSTRUCTIONS_VS2026.md`，需要手动激活 v14.42 工具集。

### 1. 编译项目 (标准 VS 2022)
在 `cVersion/build` 目录下打开终端（PowerShell 或 CMD），运行以下命令：

```cmd
cd cVersion/build

# 清理旧构建 (如果需要)
# del CMakeCache.txt && rmdir /s /q CMakeFiles

# 配置 (Ninja 生成器 + Release 模式)
cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release -DOpenCV_DIR="D:/opencv/build" -DTRT_INCLUDE_DIR="D:/TensorRT-10.x/include" -DTRT_LIB_DIR="D:/TensorRT-10.x/lib"

# 编译 (生成 exe)
cmake --build .
```

### 2. 转换模型 (ONNX -> TensorRT Engine)
C++ 版本无法直接读取 `.onnx` 文件，必须转换成 TensorRT 专用的 `.engine` 文件。
使用 TensorRT 自带的 `trtexec.exe` 工具进行转换：

```powershell
& "path/to/trtexec.exe" --onnx="yolov5m.onnx" --saveEngine="cVersion/build/models/yolov5m.engine" --fp16
```

### 3. 准备 DLL 依赖库
为了让 exe 能运行，必须把以下 DLL 文件复制到 `build` 文件夹（和 exe 在一起）：
- `nvinfer_10.dll`, `nvinfer_plugin_10.dll`, `nvonnxparser_10.dll` (来自 TensorRT/lib 或 bin)
- `cudart64_xx.dll` (来自 CUDA/bin)
- `opencv_world4xxx.dll` (来自 OpenCV/build/x64/vc16/bin)
- `zlibwapi.dll` (TensorRT 的依赖库，必须有)

## 如何运行

直接双击 `build` 文件夹下的 **`run.bat`** 即可。
*脚本会自动设置临时的环境变量（PATH），防止污染系统变量。*

### 操作说明
- **按住 [鼠标侧键上]** (Mouse Button 5 / Forward): 激活自瞄锁定。
- **按下 [END] 键**: 退出程序。

## 常见问题 (Troubleshooting)

- **闪退或报错找不到 DLL？**
  检查 `zlibwapi.dll` 和 `cudart` 是否在 exe 旁边。如果用 `run.bat` 启动，确保脚本里的路径是对的。
- **黑屏 / 无法检测？**
  请确保游戏设置为 **无边框窗口 (Borderless Window)** 或 **窗口模式**。DXGI 技术无法捕获 "全屏独占 (Exclusive Fullscreen)" 模式。
- **准星乱飞 / 瞄地？**
  检查你的 YOLOv5 模型类别。本程序默认 Class ID 0 是 "Person" (人)。如果你的模型类别顺序不同，请修改 `Detector.cpp` 中的过滤逻辑。
- **FPS 不稳定？**
  DXGI 截屏依赖于屏幕刷新。如果画面静止，FPS 可能会降低以节省资源，这是正常的。动起来就会飙升。
