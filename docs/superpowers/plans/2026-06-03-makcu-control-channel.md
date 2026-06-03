# MAKCU Control Channel Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add MAKCU as an optional mouse-output channel in the current AI Aimbot desktop control software and C++ runtime while preserving the existing Win32 mouse path as the default fallback.

**Architecture:** Keep detection, target selection, filtering, PID, One Euro, and Bezier planning unchanged. Replace only the final output call with a small mouse-output router that can send the same integer relative movement through either Win32 `mouse_event` or a MAKCU serial backend. Reuse the `makcu/src/lib` ASCII protocol behavior, but do not link the Qt debugger library into `cVersion`; the runtime should use a Qt-free Win32 serial transport so it stays lightweight and maintainable. V2 exists in the debugger code, but it is currently not working reliably, so phase 1 treats ASCII as the only production MAKCU protocol.

**Tech Stack:** C++17, Win32 serial API, existing CMake/Ninja runtime, existing WPF/.NET Framework desktop panel, existing INI config format.

---

## Current Findings

The current aimbot output is relative movement:

1. `cVersion/src/main.cpp` computes target error.
2. PID converts error to requested movement.
3. `BezierMotionPlanner` turns that into an incremental movement.
4. `AimbotController::quantizeMouseMove()` accumulates residual float movement and returns integer `moveX/moveY`.
5. `InputController::moveMousePixels(moveX, moveY)` calls `mouse_event(MOUSEEVENTF_MOVE, dx, dy, 0, 0)`.

The MAKCU implementation already exists under `makcu/src/lib`, but the reusable high-level client depends on Qt:

- `MakcuClient` inherits `QObject` and uses Qt signals.
- `SerialPort` uses `QSerialPort`.
- `AsciiProtocol` builds commands such as `km.move(10,-3)\r\n`.
- `V2Protocol` builds binary frames shaped as `[0x50][cmd][len_lo][len_hi][payload]`.
- V2 is known to be unusable right now, so do not make it a normal runtime/UI option in this integration.

Decision: do not link `makcu_lib` into `cVersion`, because that pulls Qt into the runtime. Port the small protocol encoder to `cVersion` with STL containers and use Win32 `CreateFile/WriteFile` for serial output.

Also note: `desktop/AimbotControlPanel/src/RuntimeLauncher.cs` already has a named-argument launcher that passes `--model`, `--config`, `--log-dir`, and `--log-file`, but `cVersion/src/main.cpp` currently treats `argv[1]` as a positional model path. Fix named argument parsing before relying on desktop-driven runtime launch.

## File Structure

Create runtime support files:

- `cVersion/src/RuntimeArgs.h`: Parse positional and named runtime arguments.
- `cVersion/src/RuntimeLogger.h`
- `cVersion/src/RuntimeLogger.cpp`: Mirror important runtime logs to a file when `--log-file` is provided.
- `cVersion/src/makcu/MakcuProtocol.h`
- `cVersion/src/makcu/MakcuProtocol.cpp`: Qt-free ASCII MAKCU command encoder, with V2 kept only as a reserved/experimental protocol value if needed for future work.
- `cVersion/src/makcu/MakcuSerialPort.h`
- `cVersion/src/makcu/MakcuSerialPort.cpp`: Win32 serial transport.
- `cVersion/src/MouseOutput.h`
- `cVersion/src/MouseOutput.cpp`: `Win32MouseOutput`, `MakcuMouseOutput`, and `MouseOutputRouter`.
- `cVersion/tests/ControlRuntimeTests.cpp`: Lightweight tests for args, config defaults, protocol bytes, and output routing.

Modify runtime files:

- `cVersion/src/Config.h`: Add control-channel and MAKCU settings.
- `cVersion/src/ConfigIO.h`: Persist and load new settings.
- `cVersion/src/InputController.h`: Keep as Win32-only primitive; no MAKCU logic here.
- `cVersion/src/main.cpp`: Parse runtime args, initialize logger, configure mouse output, replace direct Win32 send.
- `cVersion/CMakeLists.txt`: Add new runtime files and the new test executable.

Modify desktop panel files:

- `desktop/AimbotControlPanel/src/AimbotConfig.cs`: Add control-channel properties and INI roundtrip.
- `desktop/AimbotControlPanel/src/MainWindow.cs`: Add UI controls for control channel and MAKCU settings.
- `desktop/AimbotControlPanel/src/UiText.cs`: Add Chinese labels/descriptions.
- `desktop/AimbotControlPanel/tests/ConfigTests.cs`: Add config tests for new settings.
- `desktop/AimbotControlPanel/build.bat`
- `desktop/AimbotControlPanel/build_tests.bat`: Add any new source files if helper classes are split out.

Optional documentation:

- `docs/makcu-control-channel.md`: Short user-facing note explaining backend choices, port selection, and troubleshooting.

## Config Contract

Add a new INI section:

```ini
[ControlOutput]
control_backend=0
makcu_port=
makcu_baud=115200
makcu_protocol=0
makcu_move_segments=1
makcu_fallback_to_win32=1
makcu_reconnect_interval_ms=1000
makcu_log_io=0
```

Meanings:

- `control_backend`: `0 = Win32`, `1 = MAKCU`.
- `makcu_port`: COM port name, for example `COM3`; empty means MAKCU cannot connect.
- `makcu_baud`: serial baud rate. Default `115200`, supported presets in UI: `115200`, `921600`, `1000000`, `2000000`, `4000000`.
- `makcu_protocol`: `0 = ASCII`. `1 = V2 reserved/experimental`; if loaded, runtime must log that V2 is currently unsupported and force ASCII.
- `makcu_move_segments`: forwarded to MAKCU move command. Default `1`.
- `makcu_fallback_to_win32`: if MAKCU is selected but unavailable, send through Win32 instead of dropping movement.
- `makcu_reconnect_interval_ms`: minimum time between reconnect attempts.
- `makcu_log_io`: verbose TX logging for debugging; off by default to protect frame rate and logs.

The desktop app should only enumerate and save the COM port. It must not keep the serial port open while the runtime is running, otherwise the C++ backend cannot open the same device.

---

### Task 1: Runtime Named Arguments And Logging Foundation

**Files:**
- Create: `cVersion/src/RuntimeArgs.h`
- Create: `cVersion/src/RuntimeLogger.h`
- Create: `cVersion/src/RuntimeLogger.cpp`
- Create/Modify: `cVersion/tests/ControlRuntimeTests.cpp`
- Modify: `cVersion/src/main.cpp`
- Modify: `cVersion/CMakeLists.txt`

- [ ] **Step 1: Write failing runtime-args tests**

Add this shape to `cVersion/tests/ControlRuntimeTests.cpp`:

```cpp
#include "RuntimeArgs.h"

void namedArgumentsAreParsed() {
    const char* argv[] = {
        "AI_Aimbot_CPP.exe",
        "--model", "models/hpre.engine",
        "--config", "aimbot_config.ini",
        "--log-dir", "logs",
        "--log-file", "logs/runtime.log"
    };

    RuntimeArgs args = RuntimeArgs::Parse(9, const_cast<char**>(argv));
    require(args.modelPath == "models/hpre.engine", "named --model should parse");
    require(args.configPath == "aimbot_config.ini", "named --config should parse");
    require(args.logDir == "logs", "named --log-dir should parse");
    require(args.logFile == "logs/runtime.log", "named --log-file should parse");
}

void positionalModelStillWorks() {
    const char* argv[] = { "AI_Aimbot_CPP.exe", "models/yolo11s.engine" };
    RuntimeArgs args = RuntimeArgs::Parse(2, const_cast<char**>(argv));
    require(args.modelPath == "models/yolo11s.engine", "positional model path should still parse");
}
```

- [ ] **Step 2: Add the test target and verify failure**

Modify `cVersion/CMakeLists.txt` so `BUILD_CONTROL_TESTS` also builds `ControlRuntimeTests`.

Run:

```powershell
cmake --build cVersion\build_codex --target ControlRuntimeTests
```

Expected: compile fails because `RuntimeArgs.h` does not exist yet.

- [ ] **Step 3: Implement minimal args parser**

Implement `RuntimeArgs::Parse()` with these rules:

- `--model value`, `--config value`, `--log-dir value`, `--log-file value` are named arguments.
- First non-flag argument remains the backward-compatible positional model path.
- Unknown flags are ignored but logged later by `main.cpp` if desired.
- Empty values remain empty strings.

Suggested shape:

```cpp
struct RuntimeArgs {
    std::string modelPath;
    std::string configPath = "aimbot_config.ini";
    std::string logDir;
    std::string logFile;

    static RuntimeArgs Parse(int argc, char** argv);
};
```

- [ ] **Step 4: Implement file logger**

`RuntimeLogger` should be tiny:

- `bool open(const std::string& path)`
- `void info(const std::string& message)`
- `void warn(const std::string& message)`
- `void error(const std::string& message)`

It should always also print to `std::cout` or `std::cerr`. If the log file cannot open, continue running and print one warning.

- [ ] **Step 5: Wire args/logger into main**

In `cVersion/src/main.cpp`:

- Replace direct `ConfigIO::Load()` with `ConfigIO::Load(args.configPath.empty() ? ConfigIO::DEFAULT_CONFIG_FILE : args.configPath)`.
- Replace positional `argv[1]` logic with `args.modelPath`.
- Initialize `RuntimeLogger` before detector initialization when `args.logFile` is set.
- Log model path, config path, and output backend later after Task 6.

- [ ] **Step 6: Run tests**

Run:

```powershell
cmake --build cVersion\build_codex --target ControlRuntimeTests
cVersion\build_codex\ControlRuntimeTests.exe
```

Expected: executable prints `ControlRuntimeTests passed`.

- [ ] **Step 7: Commit**

```powershell
git add cVersion/src/RuntimeArgs.h cVersion/src/RuntimeLogger.h cVersion/src/RuntimeLogger.cpp cVersion/tests/ControlRuntimeTests.cpp cVersion/src/main.cpp cVersion/CMakeLists.txt
git commit -m "feat: add runtime args and logging foundation"
```

### Task 2: Shared Config Schema For Control Output

**Files:**
- Modify: `cVersion/src/Config.h`
- Modify: `cVersion/src/ConfigIO.h`
- Modify: `cVersion/tests/ControlRuntimeTests.cpp`
- Modify: `desktop/AimbotControlPanel/src/AimbotConfig.cs`
- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`

- [ ] **Step 1: Write failing C++ config test**

Add a test that writes an INI containing `[ControlOutput]`, calls `ConfigIO::Load(path)`, and verifies:

```cpp
require(Config.control_backend == 1, "control backend should load MAKCU");
require(Config.makcu_port == "COM7", "MAKCU port should load");
require(Config.makcu_baud == 921600, "MAKCU baud should load");
require(Config.makcu_protocol == 1, "MAKCU protocol field should load reserved V2 value");
require(Config.makcu_fallback_to_win32, "MAKCU fallback should load");
```

Expected failure: fields do not exist.

- [ ] **Step 2: Add C++ config fields**

Add defaults to `GlobalConfig`:

```cpp
int control_backend = 0;
std::string makcu_port = "";
int makcu_baud = 115200;
int makcu_protocol = 0;
int makcu_move_segments = 1;
bool makcu_fallback_to_win32 = true;
int makcu_reconnect_interval_ms = 1000;
bool makcu_log_io = false;
```

- [ ] **Step 3: Persist and load `[ControlOutput]`**

In `ConfigIO::Save()` write the section exactly as shown in the config contract. In `ConfigIO::Load()` parse each key. Clamp in later runtime code, not in parsing, so bad user input is visible in logs.

- [ ] **Step 4: Write failing desktop config roundtrip test**

In `desktop/AimbotControlPanel/tests/ConfigTests.cs`, set non-default MAKCU values, save, load, and assert equality:

```csharp
config.ControlBackend = 1;
config.MakcuPort = "COM7";
config.MakcuBaud = 921600;
config.MakcuProtocol = 1;
config.MakcuMoveSegments = 4;
config.MakcuFallbackToWin32 = false;
config.MakcuReconnectIntervalMs = 1500;
config.MakcuLogIo = true;
```

- [ ] **Step 5: Add desktop properties and INI roundtrip**

Add the same fields to `AimbotConfig` and `ConfigStore.Load/Save`. Use the same INI section and key names as C++.

- [ ] **Step 6: Run tests**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
cmake --build cVersion\build_codex --target ControlRuntimeTests
cVersion\build_codex\ControlRuntimeTests.exe
```

Expected: desktop tests pass and runtime tests pass.

- [ ] **Step 7: Commit**

```powershell
git add cVersion/src/Config.h cVersion/src/ConfigIO.h cVersion/tests/ControlRuntimeTests.cpp desktop/AimbotControlPanel/src/AimbotConfig.cs desktop/AimbotControlPanel/tests/ConfigTests.cs
git commit -m "feat: add control output config"
```

### Task 3: Qt-Free MAKCU ASCII Protocol Encoder

**Files:**
- Create: `cVersion/src/makcu/MakcuProtocol.h`
- Create: `cVersion/src/makcu/MakcuProtocol.cpp`
- Modify: `cVersion/tests/ControlRuntimeTests.cpp`
- Modify: `cVersion/CMakeLists.txt`

- [ ] **Step 1: Write failing protocol byte tests**

Cover ASCII movement and ASCII segmented movement. Do not require V2 device behavior in this phase.

```cpp
void makcuAsciiMoveBytesMatchDebugger() {
    auto data = MakcuProtocol::BuildAsciiMove(10, -3, 1);
    require(std::string(data.begin(), data.end()) == "km.move(10,-3)\r\n",
            "ASCII move bytes should match makcu debugger");
}

void makcuAsciiSegmentedMoveBytesMatchDebugger() {
    auto data = MakcuProtocol::BuildAsciiMove(100, 50, 8);
    require(std::string(data.begin(), data.end()) == "km.move(100,50,8)\r\n",
            "ASCII segmented move bytes should match makcu debugger");
}

```

- [ ] **Step 2: Verify failure**

Run:

```powershell
cmake --build cVersion\build_codex --target ControlRuntimeTests
```

Expected: compile fails because `MakcuProtocol` does not exist.

- [ ] **Step 3: Implement protocol encoder**

Use `std::vector<uint8_t>` and `std::string`; no Qt types.

Required functions:

```cpp
enum class MakcuProtocolType { Ascii = 0, V2Unsupported = 1 };

class MakcuProtocol {
public:
    static std::vector<uint8_t> BuildMove(MakcuProtocolType protocol, int dx, int dy, int segments);
    static std::vector<uint8_t> BuildAsciiMove(int dx, int dy, int segments);
};
```

Clamp segments to `1..255`. If `BuildMove()` receives `V2Unsupported`, it should return the ASCII move bytes and let the caller log the unsupported protocol warning. This keeps stale config files safe.

- [ ] **Step 4: Keep reference tests aligned**

Run the existing debugger protocol test for comparison:

```powershell
makcu\build\Release\protocol_tests.exe
```

Expected: exits `0`.

- [ ] **Step 5: Run runtime tests**

Run:

```powershell
cmake --build cVersion\build_codex --target ControlRuntimeTests
cVersion\build_codex\ControlRuntimeTests.exe
```

Expected: tests pass.

- [ ] **Step 6: Commit**

```powershell
git add cVersion/src/makcu/MakcuProtocol.h cVersion/src/makcu/MakcuProtocol.cpp cVersion/tests/ControlRuntimeTests.cpp cVersion/CMakeLists.txt
git commit -m "feat: add makcu protocol encoder"
```

### Task 4: Win32 MAKCU Serial Transport

**Files:**
- Create: `cVersion/src/makcu/MakcuSerialPort.h`
- Create: `cVersion/src/makcu/MakcuSerialPort.cpp`
- Modify: `cVersion/tests/ControlRuntimeTests.cpp`
- Modify: `cVersion/CMakeLists.txt`

- [ ] **Step 1: Write fake-transport tests first**

Do not require a real MAKCU device for automated tests. Introduce a small interface in `MakcuSerialPort.h`:

```cpp
class IMakcuSerialPort {
public:
    virtual ~IMakcuSerialPort() = default;
    virtual bool open(const std::string& portName, int baudRate) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual bool writeAll(const std::vector<uint8_t>& bytes) = 0;
    virtual std::string lastError() const = 0;
};
```

Write a fake class inside `ControlRuntimeTests.cpp` that records bytes and can simulate open/write failure. It will be used by Task 5.

- [ ] **Step 2: Implement `MakcuSerialPort`**

Use Win32 APIs:

- Normalize `COM10+` as `\\.\COM10`.
- `CreateFileA(..., GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr)`.
- Configure `DCB` with 8 data bits, no parity, one stop bit, no flow control.
- Configure short `COMMTIMEOUTS` so `WriteFile` does not stall the frame loop.
- `writeAll()` returns false if `WriteFile` fails or writes fewer bytes than requested.

- [ ] **Step 3: Add defensive error strings**

`lastError()` should include the port name and the Windows error code. Do not throw exceptions in the frame loop.

- [ ] **Step 4: Build runtime tests**

Run:

```powershell
cmake --build cVersion\build_codex --target ControlRuntimeTests
cVersion\build_codex\ControlRuntimeTests.exe
```

Expected: tests pass without a real device.

- [ ] **Step 5: Commit**

```powershell
git add cVersion/src/makcu/MakcuSerialPort.h cVersion/src/makcu/MakcuSerialPort.cpp cVersion/tests/ControlRuntimeTests.cpp cVersion/CMakeLists.txt
git commit -m "feat: add makcu serial transport"
```

### Task 5: Mouse Output Router

**Files:**
- Create: `cVersion/src/MouseOutput.h`
- Create: `cVersion/src/MouseOutput.cpp`
- Modify: `cVersion/src/InputController.h`
- Modify: `cVersion/tests/ControlRuntimeTests.cpp`
- Modify: `cVersion/CMakeLists.txt`

- [ ] **Step 1: Write routing tests**

Test these behaviors with fake Win32 and fake MAKCU outputs:

- Win32 backend sends through Win32.
- MAKCU backend sends MAKCU bytes.
- MAKCU write failure falls back to Win32 when `makcu_fallback_to_win32 = true`.
- MAKCU write failure drops movement when fallback is false.
- Zero movement sends nothing.

Example assertion shape:

```cpp
void makcuBackendSendsAsciiMove() {
    FakeSerialPort serial;
    FakeWin32Mouse win32;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig cfg;
    cfg.backend = MouseOutputBackend::Makcu;
    cfg.port = "COM7";
    cfg.baud = 115200;
    cfg.protocol = MakcuProtocolType::Ascii;
    cfg.segments = 1;
    cfg.fallbackToWin32 = true;

    router.configure(cfg);
    router.movePixels(10, -3);

    require(serial.lastWriteAsString() == "km.move(10,-3)\r\n", "MAKCU should receive ASCII move");
    require(win32.moves.empty(), "Win32 should not move when MAKCU succeeds");
}
```

- [ ] **Step 2: Implement mouse output abstractions**

Suggested interfaces:

```cpp
enum class MouseOutputBackend { Win32 = 0, Makcu = 1 };

struct MouseOutputConfig {
    MouseOutputBackend backend = MouseOutputBackend::Win32;
    std::string port;
    int baud = 115200;
    MakcuProtocolType protocol = MakcuProtocolType::Ascii;
    bool unsupportedProtocolRequested = false;
    int segments = 1;
    bool fallbackToWin32 = true;
    int reconnectIntervalMs = 1000;
    bool logIo = false;
};

class IWin32MouseOutput {
public:
    virtual ~IWin32MouseOutput() = default;
    virtual void movePixels(int dx, int dy) = 0;
};
```

`Win32MouseOutput` should wrap the existing `InputController::moveMousePixels()`.

- [ ] **Step 3: Implement MAKCU backend behavior**

`MakcuMouseOutput` should:

- Lazily connect on first movement, not at process startup.
- Reconnect at most once per `makcu_reconnect_interval_ms`.
- Send only relative move commands for the aimbot path.
- Log connect success, connect failure, write failure, fallback use, and unsupported V2 protocol requests.
- Close and reconnect if port, baud, or protocol changes after config reload.

- [ ] **Step 4: Verify tests**

Run:

```powershell
cmake --build cVersion\build_codex --target ControlRuntimeTests
cVersion\build_codex\ControlRuntimeTests.exe
```

Expected: tests pass.

- [ ] **Step 5: Commit**

```powershell
git add cVersion/src/MouseOutput.h cVersion/src/MouseOutput.cpp cVersion/src/InputController.h cVersion/tests/ControlRuntimeTests.cpp cVersion/CMakeLists.txt
git commit -m "feat: route mouse output through selectable backend"
```

### Task 6: Wire MAKCU Into The C++ Runtime Loop

**Files:**
- Modify: `cVersion/src/main.cpp`
- Modify: `cVersion/src/Config.h`
- Modify: `cVersion/src/ConfigIO.h`
- Modify: `cVersion/tests/ControlRuntimeTests.cpp`

- [ ] **Step 1: Add config-to-output mapping test**

Add a test that converts `GlobalConfig` values into `MouseOutputConfig`, verifying enum conversion, clamping, and defaults:

```cpp
Config.control_backend = 1;
Config.makcu_protocol = 1;
Config.makcu_move_segments = 0;

MouseOutputConfig out = MouseOutputConfigFromGlobal(Config);
require(out.backend == MouseOutputBackend::Makcu, "backend should map to MAKCU");
require(out.protocol == MakcuProtocolType::Ascii, "reserved V2 should be forced to ASCII");
require(out.unsupportedProtocolRequested, "reserved V2 should be flagged for logging");
require(out.segments == 1, "segments should clamp to at least 1");
```

- [ ] **Step 2: Implement mapping helper**

Place a small helper near `MouseOutput` rather than inside `main.cpp`:

```cpp
MouseOutputConfig MouseOutputConfigFromGlobal(const GlobalConfig& config);
```

- [ ] **Step 3: Replace direct Win32 output**

In `main.cpp`, create `MouseOutputRouter mouseOutput;` after config load and before the main loop.

Replace:

```cpp
InputController::moveMousePixels(moveX, moveY);
```

with:

```cpp
mouseOutput.movePixels(moveX, moveY);
```

- [ ] **Step 4: Reconfigure on config reload**

After successful `ConfigIO::Load(...)` inside the polling block, call:

```cpp
mouseOutput.configure(MouseOutputConfigFromGlobal(Config));
```

Keep desktop behavior manual-save-driven: the UI marks dirty until saved, and runtime only hot-applies after the config file changes.

- [ ] **Step 5: Add runtime startup logs**

Log:

- `Control output: Win32`
- or `Control output: MAKCU, port=COMx, baud=..., protocol=ASCII, fallback=on/off`
- if config requested V2: `MAKCU V2 is currently unsupported; forcing ASCII`

If MAKCU backend is selected with empty port, log a warning before entering the loop.

- [ ] **Step 6: Build runtime**

Run:

```powershell
cmake --build cVersion\build_codex
```

Expected: `AI_Aimbot_CPP.exe` and test executables build successfully.

- [ ] **Step 7: Commit**

```powershell
git add cVersion/src/main.cpp cVersion/src/Config.h cVersion/src/ConfigIO.h cVersion/tests/ControlRuntimeTests.cpp
git commit -m "feat: wire makcu backend into runtime"
```

### Task 7: Desktop UI For Control Channel

**Files:**
- Modify: `desktop/AimbotControlPanel/src/AimbotConfig.cs`
- Modify: `desktop/AimbotControlPanel/src/MainWindow.cs`
- Modify: `desktop/AimbotControlPanel/src/UiText.cs`
- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`
- Modify: `desktop/AimbotControlPanel/build.bat`
- Modify: `desktop/AimbotControlPanel/build_tests.bat`

- [ ] **Step 1: Add UI text assertions**

In `ConfigTests.cs`, assert the new Chinese labels exist:

```csharp
AssertEqual("控制通道", UiText.ControlOutputGroup, "control output group");
AssertEqual("MAKCU 串口", UiText.MakcuPort, "makcu port");
```

- [ ] **Step 2: Add COM port item helpers**

In `MainWindow.cs`, add helpers:

- `ControlBackendItems()` returns `Win32 原生鼠标` and `MAKCU 串口设备`.
- `MakcuProtocolItems()` returns only `ASCII`, or shows `V2` disabled/read-only with text `V2 当前不可用`.
- `MakcuBaudItems()` returns the known baud presets.
- `MakcuPortItems()` uses `System.IO.Ports.SerialPort.GetPortNames()`, sorted, plus the configured port if not currently visible.

Do not open the serial port from the desktop app.

- [ ] **Step 3: Add a string combo/text input control**

The current `Combo()` helper handles integer values. Add either:

- `StringCombo(string label, string description, List<string> items, string selectedValue, Action<string> setter)`

or:

- `TextInput(string label, string description, string value, Action<string> setter)`

Prefer `StringCombo` with editable TextBox fallback only if needed. Keep styling consistent with the existing cards.

- [ ] **Step 4: Add the control-channel card**

In `BuildAdvancedTab()` or `BuildCoreTab()`, add a `ControlGroup("控制通道", ...)` containing:

- backend combo
- MAKCU COM port selector
- baud combo
- protocol display/selector fixed to `ASCII`; if a disabled V2 option is shown, it must not be selectable for normal use
- move segments slider
- fallback toggle
- verbose IO log toggle

Recommended placement: `BuildAdvancedTab()` above `PID 控制器`, because this is runtime hardware plumbing, not aiming behavior.

- [ ] **Step 5: Update sidebar telemetry**

Add a telemetry row:

- `控制`: `Win32` or `MAKCU COMx`

If MAKCU is selected but `makcu_port` is empty, show a warning color.

- [ ] **Step 6: Preserve manual save behavior**

Changing MAKCU fields should call `MarkDirty(...)`. Starting runtime should continue calling `SaveConfig()` first. Do not introduce automatic save for every UI change.

- [ ] **Step 7: Run desktop tests and build**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
desktop\AimbotControlPanel\build.bat
```

Expected: tests pass and `desktop\AimbotControlPanel\bin\AimbotControlPanel.exe` builds.

- [ ] **Step 8: Commit**

```powershell
git add desktop/AimbotControlPanel/src/AimbotConfig.cs desktop/AimbotControlPanel/src/MainWindow.cs desktop/AimbotControlPanel/src/UiText.cs desktop/AimbotControlPanel/tests/ConfigTests.cs desktop/AimbotControlPanel/build.bat desktop/AimbotControlPanel/build_tests.bat
git commit -m "feat: add makcu controls to desktop panel"
```

### Task 8: Manual Runtime Smoke Tests

**Files:**
- Modify/Create: `docs/makcu-control-channel.md`

- [ ] **Step 1: Test Win32 default path**

Use desktop panel:

1. Set control backend to `Win32`.
2. Save.
3. Start runtime.
4. Confirm overlay starts.
5. Hold aim key in a safe test environment.

Expected:

- Runtime starts.
- Mouse movement still works as before.
- Logs include `Control output: Win32`.

- [ ] **Step 2: Test MAKCU selected without port**

Set backend to `MAKCU`, leave port empty, save and start.

Expected:

- Runtime does not crash.
- Logs warn that MAKCU port is empty.
- If fallback is enabled, movement uses Win32.
- If fallback is disabled, movement is dropped and logs explain why.

- [ ] **Step 3: Test MAKCU with connected device**

With a real MAKCU device connected:

1. Stop the standalone `makcu_debuger.exe` so it does not occupy the port.
2. Select the COM port in desktop panel.
3. Start with protocol `ASCII`, baud `115200`.
4. Enable `makcu_log_io` briefly.
5. Hold aim key and verify movement.

Expected:

- Logs show MAKCU connection success.
- TX logs include `km.move(...)` only when movement is nonzero.
- No Win32 fallback logs appear while MAKCU writes succeed.

- [ ] **Step 4: Test fallback**

With MAKCU backend selected, unplug the device or choose an invalid port.

Expected:

- Runtime logs connection/write failure.
- With fallback enabled, Win32 movement continues.
- With fallback disabled, no movement is sent.
- Runtime remains alive.

- [ ] **Step 5: Test config reload**

While runtime is running:

1. Change backend from `Win32` to `MAKCU`.
2. Save.
3. Change back to `Win32`.
4. Save.

Expected:

- Runtime notices config file change.
- MAKCU backend reconnects or closes cleanly.
- Logs show backend changes.

- [ ] **Step 6: Write user-facing docs**

Create `docs/makcu-control-channel.md` with:

- What `Win32` vs `MAKCU` means.
- How to find a COM port.
- Why the standalone MAKCU debugger must be closed before runtime uses the port.
- Recommended first settings: `ASCII`, `115200`, fallback enabled.
- Where runtime logs are written.

- [ ] **Step 7: Commit**

```powershell
git add docs/makcu-control-channel.md
git commit -m "docs: explain makcu control channel"
```

### Task 9: Final Verification

**Files:**
- No new files unless fixes are discovered.

- [ ] **Step 1: Run desktop verification**

```powershell
desktop\AimbotControlPanel\build_tests.bat
desktop\AimbotControlPanel\build.bat
```

Expected: tests pass and app builds.

- [ ] **Step 2: Run runtime verification**

```powershell
cmake --build cVersion\build_codex
cVersion\build_codex\ControlAlgorithmTests.exe
cVersion\build_codex\ControlRuntimeTests.exe
```

Expected: both test executables pass.

- [ ] **Step 3: Run MAKCU reference protocol tests**

```powershell
makcu\build\Release\protocol_tests.exe
```

Expected: exits `0`.

- [ ] **Step 4: Start runtime from desktop**

Use `desktop\AimbotControlPanel\bin\AimbotControlPanel.exe`, select a known model, save, and start runtime.

Expected:

- Runtime starts from desktop.
- Named `--model` no longer breaks startup.
- Runtime logs are created.
- Overlay remains available.

- [ ] **Step 5: Inspect logs**

Open latest logs under `desktop\AimbotControlPanel\logs`.

Expected:

- Config path and model path are correct.
- Control backend line is present.
- No repeated MAKCU reconnect spam faster than `makcu_reconnect_interval_ms`.

- [ ] **Step 6: Final commit**

```powershell
git status --short
git add cVersion desktop docs
git commit -m "feat: integrate makcu control channel"
```

## Acceptance Criteria

- Default Win32 control path behaves exactly as before when `control_backend=0`.
- Desktop UI can select Win32 or MAKCU and persists settings to the same INI consumed by C++.
- C++ runtime can parse named launcher arguments and no longer treats `--model` as a model path.
- C++ runtime can send relative `moveX/moveY` through MAKCU ASCII.
- V2 remains a reserved/unsupported value; selecting it through stale config forces ASCII with a clear log message.
- MAKCU is optional and failure-tolerant; no device is required to run the aimbot with Win32.
- Automated tests cover protocol bytes, config roundtrip, argument parsing, and fallback routing.
- Real-device behavior is verified manually and documented.

## Risks And Mitigations

- **Qt dependency creep:** Do not link `makcu_lib` into `cVersion`; port only the tiny protocol encoder.
- **COM port contention:** Desktop panel must not open the serial port while runtime is running.
- **Frame loop stalls:** Serial writes need short timeouts and no blocking reads in the aim loop.
- **Fallback surprises:** Make fallback visible in logs and in config. Default fallback on preserves current usability.
- **Runtime launch mismatch:** Fix `--model` parsing before adding MAKCU UI, because desktop already uses named args.
- **V2 device compatibility:** V2 is currently known not to work. Do not expose it as a production option until a separate V2 debugging task proves it on a real device.
