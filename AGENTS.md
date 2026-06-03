# AGENTS.md — AI Aimbot (RootKit)

## Project overview

AI aimbot using YOLO-based detection (v5/v11) for humanoid characters in any game. Visual-only (screenshot-based), no memory injection. Windows-only. Unsupported by original maintainers.

**Primary version: `cVersion/`** — C++/TensorRT high-performance rewrite.
**Legacy:** Python scripts (`main.py`, `main_onnx.py`, `main_tensorrt.py`) — older, simpler, may still work.

## Primary entrypoint: `cVersion/`

C++ executable with TensorRT inference, DXGI screen capture, and an ImGui overlay.

| Key | Action |
|---|---|
| **Mouse5** (side button) | Activate aimbot (hold) |
| **O** | Toggle aimbot on/off |
| **P** | Toggle ImGui menu overlay |
| **END** | Exit |

**Build system:** CMake + Ninja, C++17. Fetches ImGui v1.90.4 via `FetchContent`.
**Targets VS 2022** (v143 toolset); also VS 2026 Preview with v14.42 toolset (see `BUILD_INSTRUCTIONS_VS2026.md`).

### cVersion architecture

```
cVersion/
├── src/
│   ├── main.cpp            # Entry point, main loop, AimbotController
│   ├── Common.h            # Detection struct (box, confidence, classId)
│   ├── Config.h/.cpp       # Global config singleton
│   ├── ConfigIO.h          # Read/write config to file
│   ├── ScreenGrabber.h/.cpp/.cu   # DXGI Desktop Duplication capture
│   ├── Detector.h/.cpp/.cu        # TensorRT engine wrapper (Pimpl pattern)
│   ├── Preprocess.h/.cpp/.cu      # CPU/GPU preprocess (center crop + CHW)
│   ├── InputController.h   # mouse_event + GetAsyncKeyState wrappers
│   ├── PIDController.h     # PID-based mouse movement smoothing
│   ├── KalmanTracker.h     # Kalman filter for target tracking/prediction
│   ├── Overlay.h/.cpp      # DX11 + ImGui overlay (visualization + config UI)
│   └── main.py             # Python launcher/testing script — NOT the entrypoint
├── build/                  # Compile output (exe, DLLs, run.bat)
├── CMakeLists.txt
├── BUILD_INSTRUCTIONS_VS2026.md
└── README_CPP.md
```

**Key design decisions:**
- `Detector.h` uses **Pimpl** (opaque `void*`) to avoid exposing `NvInfer.h` in the header, keeping compile times low.
- `.cu` files exist for GPU-accelerated paths but the project defaults to **pure C++ `.cpp` compilation** to avoid `cudafe++` crashes under VS2026 Preview.
- Model input is fixed to **640×640**. Screen capture adjusts region size around screen center via `Config.capture_width` / `Config.capture_height`.
- Target selection: closest to crosshair (mode 0), highest confidence (1), or largest box (2). Filterable by class ID.

### cVersion build & run

```powershell
cd cVersion
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
    -DOpenCV_DIR="D:/opencv/build" `
    -DTRT_INCLUDE_DIR="D:/TensorRT-10.x/include" `
    -DTRT_LIB_DIR="D:/TensorRT-10.x/lib"
cmake --build build
```

Before running, convert the ONNX model to TensorRT engine:
```powershell
trtexec --onnx=yolov5m.onnx --saveEngine=cVersion/build/models/yolov5m.engine --fp16
```

Copy required DLLs to `build/`: `nvinfer_10.dll`, `nvinfer_plugin_10.dll`, `nvonnxparser_10.dll`, `cudart64_*.dll`, `opencv_world4*.dll`, `zlibwapi.dll`. Then run `build\run.bat`.

### cVersion dependencies

- **VS 2022** (or 2026 Preview + v14.42 toolset), CMake, Ninja
- **CUDA Toolkit 13.x** (runtime only — no `.cu` compilation required by default)
- **TensorRT 10.x** (headers + libs + DLLs)
- **OpenCV 4.x** (prebuilt Windows package)
- **NVIDIA GPU** (RTX 30xx/40xx recommended)
- Game must be **borderless window** or **windowed** — DXGI cannot capture exclusive fullscreen.

## Legacy Python scripts

| Script | Engine | GPU | Notes |
|---|---|---|---|
| `main.py` | PyTorch (torch.hub) | NVIDIA recommended | Downloads YOLOv5s at runtime |
| `main_onnx.py` | ONNX Runtime | No | Separate screenshot thread, set `onnxChoice` in `config.py` |
| `main_tensorrt.py` | TensorRT 8.6 | NVIDIA only | CUDA 11.8 + CuDNN 8.9 + CuPy |

Python requires: Python 3.11, CUDA Toolkit 11.8, `pip install torch==2.0.1 --index-url https://download.pytorch.org/whl/cu118`, then `pip install -r requirements.txt`.

Python keybinds: **CAPS_LOCK** to toggle aimbot, **Q** to quit.
Settings in `config.py` (explicit imports, never `from config import *`).

## Shared directories

- `utils/`, `models/` — forked from Ultralytics YOLOv5 (local library code, not pip packages). Used by Python scripts **and** cVersion for model export.
- `ultralytics1/` — stale duplicate of `utils/`. Ignore entirely.
- `export.py` — YOLOv5 export script (convert `.pt` → `.onnx` / `.engine`).
- `customScripts/`, `customModels/` — community contributions.
- `Conda/` — Miniconda setup tutorials (historical).

## Gotchas

- Python: the model is **downloaded at runtime** by `torch.hub.load()` in `main.py`. First run needs internet.
- Python: `maskSide` is imported **inside the loop** in `main.py` and `main_tensorrt.py` — don't refactor without testing.
- cVersion: `.cu` files exist but are **not compiled by default** — the project uses `.cpp` to avoid nvcc issues. CUDA is used only at runtime (TensorRT + cudaMalloc/cudaMemcpy).
- cVersion: the engine file path is relative — `../../models/yolo11s.engine` then falls back to `models/yolo11s.engine`.
- cVersion: Config is auto-persisted to disk via `ConfigIO.h` whenever modified through the ImGui overlay.
- `.gitignore` explicitly allows `yolov5*Half.onnx` and `yolov5*Half.engine` (pre-built models checked into repo).
- CUDA out-of-memory errors sometimes need a full system reboot.
- No tests, lint, CI, or type-checking pipeline exists.
