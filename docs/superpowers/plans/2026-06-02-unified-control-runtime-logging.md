# Unified Control Runtime Logging Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn the desktop control panel into the single user-facing entrypoint, launch the C++ runtime as a background core, and add durable runtime logs so startup/overlay/model failures are visible during development.

**Architecture:** Keep the WPF control panel and C++ TensorRT runtime as separate processes for stability and maintainability. In v1, the panel writes the shared INI config, launches `AI_Aimbot_CPP.exe` through `run.bat` in the background, passes explicit `--config`, `--model`, `--log-dir`, and `--log-file` arguments, polls process status, and shows log locations. In v2, add Windows Named Pipe IPC for explicit command/status exchange; the v1 logging and argument contract should be designed so IPC can be added without rewriting startup.

**Tech Stack:** C# WPF on .NET Framework `csc.exe`, C++17/CMake/Ninja, Windows process management, INI config sharing, structured text logs, existing TensorRT/OpenCV/DXGI runtime.

---

## Scope

This plan improves the already-created desktop control panel. It does not retrain models, change aiming algorithms, or redesign the visual style from scratch.

**Definition of done for v1:**
- User opens one desktop app and never needs to manually run `run.bat`.
- Starting the runtime no longer leaves a confusing black console window.
- The panel shows whether the runtime is starting, running, stopped, or exited.
- The panel shows where stdout/stderr and structured runtime logs are stored.
- C++ logs initialization milestones, model/config paths, overlay initialization, capture initialization, detector failures, config reloads, FPS summaries, and shutdown reason.
- The panel separates "HUD preview" from the real screen overlay.
- `show_overlay` is an actual C++ drawing gate, not a dead config flag.

**Definition of done for v2:**
- Add a minimal Named Pipe protocol after v1 is stable.
- Panel can ask runtime for live status instead of relying only on process polling/logs.
- Runtime can report `Ready`, `InitFailed`, `RuntimeError`, FPS, detection count, current model, and overlay state.

---

## File Structure

### Desktop control panel

- Modify: `desktop/AimbotControlPanel/src/AppPaths.cs`
  - Add panel log directory paths.
  - Keep runtime config path resolved to the selected runtime build folder.

- Create: `desktop/AimbotControlPanel/src/RuntimeLogPaths.cs`
  - Own all log path generation.
  - Produce per-launch timestamped logs and stable latest log paths.
  - No WPF dependencies.

- Modify: `desktop/AimbotControlPanel/src/RuntimeLauncher.cs`
  - Build a hidden `cmd.exe /c run.bat ...` command.
  - Pass selected model, config path, log dir, and structured log file explicitly.
  - Redirect stdout/stderr to files without blocking on redirected streams.

- Create: `desktop/AimbotControlPanel/src/RuntimeProcessController.cs`
  - Own start/stop/status polling for `AI_Aimbot_CPP`.
  - Track last launch time, launcher process id, and last known status.
  - Keep `MainWindow.cs` from becoming more process-management heavy.

- Modify: `desktop/AimbotControlPanel/src/MainWindow.cs`
  - Wire runtime process controller.
  - Add one-second status timer.
  - Separate HUD preview label from screen overlay controls.
  - Add visible log path/status fields and buttons where appropriate.

- Modify: `desktop/AimbotControlPanel/src/UiText.cs`
  - Add Chinese labels for runtime status, log labels, HUD preview, and screen overlay.

- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`
  - Add/finish tests for launcher logging, log paths, UI labels, and config round trip.

- Modify: `desktop/AimbotControlPanel/build.bat`
  - Include new C# files.

- Modify: `desktop/AimbotControlPanel/build_tests.bat`
  - Include new C# files.

### C++ runtime

- Create: `cVersion/src/RuntimeArgs.h`
  - Header-only or lightweight parser for `--config`, `--model`, `--log-dir`, and `--log-file`.
  - Testable without TensorRT.

- Create: `cVersion/src/RuntimeLogger.h`
  - Header-only logger or lightweight class with no TensorRT dependency.
  - Writes timestamped lines to a runtime log file.
  - Optionally mirrors lines to `std::cout` so existing stdout logs remain useful.

- Modify: `cVersion/src/ConfigIO.h`
  - Keep existing `Load(filename)` / `Save(filename)` API.
  - Ensure runtime uses the explicit config path instead of relying only on current working directory.

- Modify: `cVersion/src/main.cpp`
  - Parse runtime args before `ConfigIO::Load`.
  - Load config from explicit `--config`.
  - Select model in this priority: `--model`, config `model_path`, fallback engines.
  - Poll the explicit config file for hot reload.
  - Log initialization and runtime milestones.

- Modify: `cVersion/src/Overlay.cpp`
  - Gate ESP drawing with `Config.show_overlay`.
  - Keep transparent overlay window alive even when drawing is disabled.

- Modify: `cVersion/tests/ControlAlgorithmTests.cpp`
  - Add pure C++ tests for `RuntimeArgs` parser and logger path behavior.

- Modify: `cVersion/CMakeLists.txt`
  - Ensure test target can include new lightweight runtime headers.

---

### Task 1: Lock The Launcher And UI Text Contract

**Files:**
- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`
- Modify: `desktop/AimbotControlPanel/src/UiText.cs`
- Modify: `desktop/AimbotControlPanel/src/RuntimeLauncher.cs`

- [ ] **Step 1: Write/finish failing C# tests**

The current workspace already has a RED test direction for this. Keep it, and make it precise:

```csharp
private static void RuntimeLauncherStartsHiddenAndWritesLogs()
{
    var runtimeLog = Path.Combine(logDir, "runtime_20260602_123045.log");
    var info = RuntimeLauncher.CreateStartInfo(runBat, model, configPath, logDir, runtimeLog, stdoutLog, stderrLog);

    AssertEqual("cmd.exe", Path.GetFileName(info.FileName).ToLowerInvariant(), "launcher path");
    AssertEqual(false, info.UseShellExecute, "shell execute");
    AssertEqual(true, info.CreateNoWindow, "hidden console");
    AssertContains(info.Arguments, "\"" + runBat + "\"", "run.bat");
    AssertContains(info.Arguments, "--model \"" + model + "\"", "model arg");
    AssertContains(info.Arguments, "--config \"" + configPath + "\"", "config arg");
    AssertContains(info.Arguments, "--log-dir \"" + logDir + "\"", "log dir arg");
    AssertContains(info.Arguments, "--log-file \"" + runtimeLog + "\"", "runtime log arg");
    AssertContains(info.Arguments, "> \"" + stdoutLog + "\"", "stdout redirect");
    AssertContains(info.Arguments, "2> \"" + stderrLog + "\"", "stderr redirect");
    if (!info.Arguments.StartsWith("/d /s /c \"\"", StringComparison.Ordinal))
    {
        throw new InvalidOperationException("cmd command should use the safe nested quote form: " + info.Arguments);
    }
    if (!info.Arguments.EndsWith("\"\"", StringComparison.Ordinal))
    {
        throw new InvalidOperationException("cmd command should end with a closing nested quote pair: " + info.Arguments);
    }
}
```

Add helper if missing:

```csharp
private static void AssertContains(string text, string expected, string label)
{
    if (text == null || !text.Contains(expected))
    {
        throw new InvalidOperationException(label + ": expected to contain <" + expected + "> got <" + text + ">");
    }
}
```

- [ ] **Step 2: Run tests to verify RED**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: FAIL because `UiText.HudPreviewTitle`, `UiText.ScreenOverlayTitle`, and the new `RuntimeLauncher.CreateStartInfo(...)` overload do not exist yet.

- [ ] **Step 3: Add UI text constants**

In `desktop/AimbotControlPanel/src/UiText.cs`, add:

```csharp
public const string HudPreviewTitle = "HUD \u9884\u89c8\uff08\u4ec5\u754c\u9762\u9884\u89c8\uff09";
public const string HudPreviewNote = "\u8fd9\u91cc\u53ea\u662f\u754c\u9762\u9884\u89c8\uff1b\u6e38\u620f\u753b\u9762\u4e0a\u7684\u771f\u5b9e\u6846\u7ebf\u7531\u5c4f\u5e55 Overlay \u63a7\u5236\u3002";
public const string ScreenOverlayTitle = "\u5c4f\u5e55 Overlay";
public const string ScreenOverlayDescription = "\u63a7\u5236\u6e38\u620f\u753b\u9762\u4e0a\u7684\u771f\u5b9e\u53e0\u52a0\u5c42";
public const string RuntimeStarting = "\u542f\u52a8\u4e2d";
public const string RuntimeRunning = "\u8fd0\u884c\u4e2d";
public const string RuntimeStopped = "\u79bb\u7ebf";
public const string RuntimeExited = "\u5df2\u9000\u51fa";
public const string RuntimeLogs = "\u8fd0\u884c\u65e5\u5fd7";
public const string RuntimeNotStarted = "\u5c1a\u672a\u542f\u52a8\u8fd0\u884c\u7aef";
public const string OpenLogFolder = "\u6253\u5f00\u65e5\u5fd7\u76ee\u5f55";
public const string OverlayShown = "\u663e\u793a";
public const string OverlayHidden = "\u9690\u85cf";
```

- [ ] **Step 4: Implement hidden logged launcher**

In `desktop/AimbotControlPanel/src/RuntimeLauncher.cs`, replace the old shell-execute launch with a hidden `cmd.exe` launch:

```csharp
public static ProcessStartInfo CreateStartInfo(
    string runBatPath,
    string modelPath,
    string configPath,
    string logDir,
    string runtimeLogPath,
    string stdoutLogPath,
    string stderrLogPath)
{
    Directory.CreateDirectory(logDir);

    var command =
        CmdArg(runBatPath)
        + Arg("--model", modelPath)
        + Arg("--config", configPath)
        + Arg("--log-dir", logDir)
        + Arg("--log-file", runtimeLogPath)
        + " > " + CmdArg(stdoutLogPath)
        + " 2> " + CmdArg(stderrLogPath);

    return new ProcessStartInfo
    {
        FileName = "cmd.exe",
        Arguments = "/d /s /c " + CmdCommand(command),
        WorkingDirectory = Path.GetDirectoryName(runBatPath),
        UseShellExecute = false,
        CreateNoWindow = true,
        WindowStyle = ProcessWindowStyle.Hidden
    };
}

private static string Arg(string name, string value)
{
    return string.IsNullOrEmpty(value) ? "" : " " + name + " " + CmdArg(value);
}
```

Add helpers that are explicit about `cmd.exe` quoting:

```csharp
private static string CmdCommand(string command)
{
    return "\"" + command + "\"";
}

private static string CmdArg(string value)
{
    if (value.IndexOf('"') >= 0)
    {
        throw new ArgumentException("Command arguments may not contain quotes.", "value");
    }
    return "\"" + value + "\"";
}
```

The final command shape must look like:

```text
/d /s /c ""E:\...\run.bat" --model "E:\...\model.engine" --config "E:\...\aimbot_config.ini" --log-dir "E:\...\logs" --log-file "E:\...\runtime_20260602_123045.log" > "E:\...\runtime_stdout_latest.log" 2> "E:\...\runtime_stderr_latest.log""
```

- [ ] **Step 5: Run C# tests to verify GREEN**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: PASS for launcher/UI text tests. If unrelated existing tests fail, fix them before continuing.

- [ ] **Step 6: Commit**

```powershell
git add desktop/AimbotControlPanel/tests/ConfigTests.cs desktop/AimbotControlPanel/src/UiText.cs desktop/AimbotControlPanel/src/RuntimeLauncher.cs
git commit -m "feat: launch runtime hidden with logs"
```

---

### Task 2: Add Log Path Ownership In The Control Panel

**Files:**
- Create: `desktop/AimbotControlPanel/src/RuntimeLogPaths.cs`
- Modify: `desktop/AimbotControlPanel/src/AppPaths.cs`
- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`
- Modify: `desktop/AimbotControlPanel/build.bat`
- Modify: `desktop/AimbotControlPanel/build_tests.bat`

- [ ] **Step 1: Write failing tests for log paths**

Add a test:

```csharp
private static void RuntimeLogPathsCreateStableLatestAndLaunchSpecificFiles()
{
    var root = CreateTempDir();
    var logDir = Path.Combine(root, "desktop", "AimbotControlPanel", "logs");

    var paths = RuntimeLogPaths.Create(logDir, new DateTime(2026, 6, 2, 12, 30, 45));

    AssertEqual(logDir, paths.DirectoryPath, "log dir");
    AssertEqual(Path.Combine(logDir, "runtime_stdout_latest.log"), paths.StdoutLatestPath, "stdout latest");
    AssertEqual(Path.Combine(logDir, "runtime_stderr_latest.log"), paths.StderrLatestPath, "stderr latest");
    AssertEqual(true, Path.GetFileName(paths.RuntimeLogPath).StartsWith("runtime_20260602_123045_", StringComparison.Ordinal), "runtime structured log prefix");
    AssertEqual(".log", Path.GetExtension(paths.RuntimeLogPath), "runtime structured log extension");

    var secondPaths = RuntimeLogPaths.Create(logDir, new DateTime(2026, 6, 2, 12, 30, 45));
    if (paths.RuntimeLogPath == secondPaths.RuntimeLogPath)
    {
        throw new InvalidOperationException("runtime structured log path should be unique per launch");
    }
}
```

- [ ] **Step 2: Run tests to verify RED**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: compile failure because `RuntimeLogPaths` does not exist.

- [ ] **Step 3: Implement `RuntimeLogPaths`**

Create `desktop/AimbotControlPanel/src/RuntimeLogPaths.cs`:

```csharp
public sealed class RuntimeLogPaths
{
    public string DirectoryPath { get; private set; }
    public string StdoutLatestPath { get; private set; }
    public string StderrLatestPath { get; private set; }
    public string RuntimeLogPath { get; private set; }

    public static RuntimeLogPaths Create(string directoryPath, DateTime now)
    {
        var stamp = now.ToString("yyyyMMdd_HHmmss", CultureInfo.InvariantCulture);
        return new RuntimeLogPaths
        {
            DirectoryPath = directoryPath,
            StdoutLatestPath = Path.Combine(directoryPath, "runtime_stdout_latest.log"),
            StderrLatestPath = Path.Combine(directoryPath, "runtime_stderr_latest.log"),
            RuntimeLogPath = Path.Combine(directoryPath, "runtime_" + stamp + "_" + Guid.NewGuid().ToString("N").Substring(0, 8) + ".log")
        };
    }
}
```

Add required `using System;`, `using System.Globalization;`, `using System.IO;`.

- [ ] **Step 4: Add log directory to `AppPaths`**

Add property:

```csharp
public string PanelLogDir { get; private set; }
```

Resolve to:

```csharp
PanelLogDir = Path.Combine(root, "desktop", "AimbotControlPanel", "logs")
```

- [ ] **Step 5: Update build scripts**

Add `"%PANEL_DIR%src\RuntimeLogPaths.cs" ^` to both:

```text
desktop/AimbotControlPanel/build.bat
desktop/AimbotControlPanel/build_tests.bat
```

- [ ] **Step 6: Run tests**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: PASS.

- [ ] **Step 7: Commit**

```powershell
git add desktop/AimbotControlPanel/src/RuntimeLogPaths.cs desktop/AimbotControlPanel/src/AppPaths.cs desktop/AimbotControlPanel/tests/ConfigTests.cs desktop/AimbotControlPanel/build.bat desktop/AimbotControlPanel/build_tests.bat
git commit -m "feat: add runtime log path ownership"
```

---

### Task 3: Runtime Process Controller And Live Status Polling

**Files:**
- Create: `desktop/AimbotControlPanel/src/RuntimeProcessController.cs`
- Modify: `desktop/AimbotControlPanel/src/MainWindow.cs`
- Modify: `desktop/AimbotControlPanel/build.bat`
- Modify: `desktop/AimbotControlPanel/build_tests.bat`
- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`

- [ ] **Step 1: Write failing pure tests for status mapping**

Avoid WPF in tests. Test a small pure method:

```csharp
private static void RuntimeProcessControllerFormatsStatus()
{
    AssertEqual(UiText.RuntimeStopped, RuntimeProcessController.FormatStatus(RuntimeState.Stopped), "offline");
    AssertEqual(UiText.RuntimeStarting, RuntimeProcessController.FormatStatus(RuntimeState.Starting), "starting");
    AssertEqual(UiText.RuntimeRunning, RuntimeProcessController.FormatStatus(RuntimeState.Running), "running");
    AssertEqual(UiText.RuntimeExited, RuntimeProcessController.FormatStatus(RuntimeState.Exited), "exited");
}
```

- [ ] **Step 2: Run tests to verify RED**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: compile failure because `RuntimeProcessController` does not exist.

- [ ] **Step 3: Implement process controller**

Create a focused controller:

```csharp
public enum RuntimeState
{
    Stopped,
    Starting,
    Running,
    Exited
}

public sealed class RuntimeProcessController
{
    private Process _launcherProcess;
    private DateTime _lastStartUtc;

    public RuntimeLogPaths LastLogPaths { get; private set; }
    public RuntimeState State { get; private set; }

    public Process Start(ProcessStartInfo startInfo, RuntimeLogPaths logPaths)
    {
        LastLogPaths = logPaths;
        _lastStartUtc = DateTime.UtcNow;
        State = RuntimeState.Starting;
        _launcherProcess = Process.Start(startInfo);
        return _launcherProcess;
    }

    public bool IsRuntimeRunning()
    {
        return Process.GetProcessesByName("AI_Aimbot_CPP").Length > 0;
    }

    public void Refresh()
    {
        if (IsRuntimeRunning())
        {
            State = RuntimeState.Running;
            return;
        }

        if (State == RuntimeState.Running)
        {
            State = RuntimeState.Exited;
            return;
        }

        if (State == RuntimeState.Starting &&
            (_launcherProcess == null || _launcherProcess.HasExited || (DateTime.UtcNow - _lastStartUtc).TotalSeconds > 8))
        {
            State = RuntimeState.Exited;
        }
    }

    public void MarkStopped()
    {
        State = RuntimeState.Stopped;
    }

    public static string FormatStatus(RuntimeState state)
    {
        if (state == RuntimeState.Running) return UiText.RuntimeRunning;
        if (state == RuntimeState.Starting) return UiText.RuntimeStarting;
        if (state == RuntimeState.Exited) return UiText.RuntimeExited;
        return UiText.RuntimeStopped;
    }
}
```

Do not put WPF controls in this class.

- [ ] **Step 4: Wire `MainWindow` timer**

In `desktop/AimbotControlPanel/src/MainWindow.cs`:

Add:

```csharp
using System.Windows.Threading;
```

Add fields:

```csharp
private readonly RuntimeProcessController _runtimeController = new RuntimeProcessController();
private DispatcherTimer _runtimePollTimer;
private TextBlock _logStatus;
```

After `BuildShell()`:

```csharp
_runtimePollTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
_runtimePollTimer.Tick += delegate
{
    _runtimeController.Refresh();
    BuildTelemetry();
    UpdatePreviewAndStatus();
};
_runtimePollTimer.Start();
```

- [ ] **Step 5: Update start flow**

Replace direct `Process.Start(psi)` with:

```csharp
SaveConfig();
var logPaths = RuntimeLogPaths.Create(_paths.PanelLogDir, DateTime.Now);
var psi = RuntimeLauncher.CreateStartInfo(
    _paths.RuntimeRunBatPath,
    _config.ModelPath,
    _paths.RuntimeConfigPath,
    logPaths.DirectoryPath,
    logPaths.RuntimeLogPath,
    logPaths.StdoutLatestPath,
    logPaths.StderrLatestPath);

_runtimeController.Start(psi, logPaths);
_saveStatus.Text = UiText.RuntimeStarting;
RefreshAll();
```

- [ ] **Step 6: Update stop flow**

Keep killing `AI_Aimbot_CPP`, but use `_runtimeController.IsRuntimeRunning()` where possible. After stop, call:

```csharp
_runtimeController.MarkStopped();
_runtimeController.Refresh();
RefreshAll();
```

- [ ] **Step 7: Update build scripts**

Add `"%PANEL_DIR%src\RuntimeProcessController.cs" ^` to both C# build scripts.

- [ ] **Step 8: Run tests and build**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
desktop\AimbotControlPanel\build.bat
```

Expected: tests pass and `desktop\AimbotControlPanel\bin\AimbotControlPanel.exe` builds.

- [ ] **Step 9: Commit**

```powershell
git add desktop/AimbotControlPanel/src/RuntimeProcessController.cs desktop/AimbotControlPanel/src/MainWindow.cs desktop/AimbotControlPanel/tests/ConfigTests.cs desktop/AimbotControlPanel/build.bat desktop/AimbotControlPanel/build_tests.bat
git commit -m "feat: track background runtime status"
```

---

### Task 4: Separate HUD Preview From Real Screen Overlay In UI

**Files:**
- Modify: `desktop/AimbotControlPanel/src/MainWindow.cs`
- Modify: `desktop/AimbotControlPanel/src/UiText.cs`
- Modify: `desktop/AimbotControlPanel/tests/ConfigTests.cs`

- [ ] **Step 1: Add/keep UI label tests**

Ensure `ChineseUiTextProvidesRequiredLabels` checks:

```csharp
AssertEqual("HUD \u9884\u89c8\uff08\u4ec5\u754c\u9762\u9884\u89c8\uff09", UiText.HudPreviewTitle, "hud preview title");
AssertEqual("\u5c4f\u5e55 Overlay", UiText.ScreenOverlayTitle, "screen overlay title");
AssertEqual("\u5c1a\u672a\u542f\u52a8\u8fd0\u884c\u7aef", UiText.RuntimeNotStarted, "runtime not started");
```

- [ ] **Step 2: Run tests**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: PASS if Task 1 is complete.

- [ ] **Step 3: Rename preview title**

In `BuildPreviewPanel()`, replace:

```csharp
MonoText(" HUD \u9884\u89c8", "#a1a1aa", 12)
```

with:

```csharp
MonoText(" " + UiText.HudPreviewTitle, "#a1a1aa", 12)
```

Add a small muted note:

```csharp
stack.Children.Add(Description(UiText.HudPreviewNote));
```

- [ ] **Step 4: Add actual screen overlay toggle**

In `BuildCoreTab()` under the visual overlay control group, add the first toggle:

```csharp
Toggle(UiText.ScreenOverlayTitle, UiText.ScreenOverlayDescription, _config.ShowOverlay, delegate(bool v) { _config.ShowOverlay = v; }),
```

Keep the existing box, target line, center marker, tracking info, and FPS toggles as sub-options.

- [ ] **Step 5: Add status line**

In `BuildTelemetry()`, add:

```csharp
_telemetryPanel.Children.Add(StatusRow("Overlay", _config.ShowOverlay ? UiText.OverlayShown : UiText.OverlayHidden, _config.ShowOverlay ? "#34d399" : "#71717a"));
```

- [ ] **Step 6: Run tests and build**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
desktop\AimbotControlPanel\build.bat
```

Expected: tests pass and panel builds.

- [ ] **Step 7: Commit**

```powershell
git add desktop/AimbotControlPanel/src/MainWindow.cs desktop/AimbotControlPanel/src/UiText.cs desktop/AimbotControlPanel/tests/ConfigTests.cs
git commit -m "feat: separate hud preview from screen overlay controls"
```

---

### Task 5: C++ Runtime Arguments

**Files:**
- Create: `cVersion/src/RuntimeArgs.h`
- Modify: `cVersion/tests/ControlAlgorithmTests.cpp`
- Modify: `cVersion/src/main.cpp`

- [ ] **Step 1: Write failing parser tests**

In `cVersion/tests/ControlAlgorithmTests.cpp`, include:

```cpp
#include "RuntimeArgs.h"
```

Add:

```cpp
void runtimeArgsParseNamedValues() {
    const char* argv[] = {
        "AI_Aimbot_CPP.exe",
        "--model", "E:\\models\\hpre.engine",
        "--config", "E:\\runtime\\aimbot_config.ini",
        "--log-dir", "E:\\logs",
        "--log-file", "E:\\logs\\runtime_20260602_123045.log"
    };

    RuntimeArgs args = RuntimeArgs::Parse(9, const_cast<char**>(argv));
    require(args.modelPath == "E:\\models\\hpre.engine", "model arg should parse");
    require(args.configPath == "E:\\runtime\\aimbot_config.ini", "config arg should parse");
    require(args.logDir == "E:\\logs", "log dir should parse");
    require(args.logFilePath == "E:\\logs\\runtime_20260602_123045.log", "log file should parse");
}

void runtimeArgsKeepLegacyFirstPositionalModel() {
    const char* argv[] = { "AI_Aimbot_CPP.exe", "E:\\models\\legacy.engine" };

    RuntimeArgs args = RuntimeArgs::Parse(2, const_cast<char**>(argv));
    require(args.modelPath == "E:\\models\\legacy.engine", "legacy positional model should still work");
}
```

Call both from `main()` in the test file.

- [ ] **Step 2: Run tests to verify RED**

Run:

```powershell
cVersion\build_codex\ControlAlgorithmTests.exe
```

Expected: compile will fail until the test target is rebuilt because `RuntimeArgs.h` does not exist. If running old binary, rebuild first:

```powershell
cmd.exe /c "call C:\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 >nul && C:\BuildTools\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build E:\Programming\AI-Aimbot\cVersion\build_codex --target ControlAlgorithmTests"
```

- [ ] **Step 3: Implement `RuntimeArgs.h`**

Create header-only parser:

```cpp
#pragma once

#include <string>

struct RuntimeArgs {
    std::string modelPath;
    std::string configPath = "aimbot_config.ini";
    std::string logDir;
    std::string logFilePath;

    static RuntimeArgs Parse(int argc, char** argv) {
        RuntimeArgs args;
        for (int i = 1; i < argc; ++i) {
            std::string key = argv[i] ? argv[i] : "";
            auto next = [&]() -> std::string {
                if (i + 1 >= argc || !argv[i + 1]) return "";
                ++i;
                return argv[i];
            };

            if (key == "--model") {
                args.modelPath = next();
            } else if (key == "--config") {
                args.configPath = next();
            } else if (key == "--log-dir") {
                args.logDir = next();
            } else if (key == "--log-file") {
                args.logFilePath = next();
            } else if (!key.empty() && key.rfind("--", 0) != 0 && args.modelPath.empty()) {
                args.modelPath = key;
            }
        }
        return args;
    }
};
```

- [ ] **Step 4: Use parsed args in `main.cpp`**

At the top:

```cpp
#include "RuntimeArgs.h"
```

Inside `main` before config load:

```cpp
RuntimeArgs runtimeArgs = RuntimeArgs::Parse(argc, argv);
ConfigIO::Load(runtimeArgs.configPath);
```

Replace model selection priority:

```cpp
if (!runtimeArgs.modelPath.empty()) {
    modelPath = runtimeArgs.modelPath;
} else if (!Config.model_path.empty()) {
    modelPath = Config.model_path;
} else {
    // existing fallback chain
}
```

Replace config file polling:

```cpp
GetFileWriteTime(runtimeArgs.configPath, lastConfigWriteTime);
...
if (GetFileWriteTime(runtimeArgs.configPath, currentConfigWriteTime) &&
    FileTimeChanged(currentConfigWriteTime, lastConfigWriteTime)) {
    if (ConfigIO::Load(runtimeArgs.configPath)) {
        lastConfigWriteTime = currentConfigWriteTime;
        std::cout << "Runtime config reloaded." << std::endl;
    }
}
```

- [ ] **Step 5: Rebuild and run control tests**

Run:

```powershell
cmd.exe /c "call C:\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 >nul && C:\BuildTools\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build E:\Programming\AI-Aimbot\cVersion\build_codex --target ControlAlgorithmTests"
cVersion\build_codex\ControlAlgorithmTests.exe
```

Expected: tests pass.

- [ ] **Step 6: Commit**

```powershell
git add cVersion/src/RuntimeArgs.h cVersion/src/main.cpp cVersion/tests/ControlAlgorithmTests.cpp
git commit -m "feat: add explicit runtime launch arguments"
```

---

### Task 6: C++ Structured Runtime Logging

**Files:**
- Create: `cVersion/src/RuntimeLogger.h`
- Modify: `cVersion/src/main.cpp`
- Modify: `cVersion/tests/ControlAlgorithmTests.cpp`

- [ ] **Step 1: Write failing logger tests**

In `ControlAlgorithmTests.cpp`, include:

```cpp
#include "RuntimeLogger.h"
```

Add:

```cpp
void runtimeLoggerWritesMessagesToFile() {
    const std::string dir = "runtime_logger_test_logs";
    const std::string path = dir + "\\test_runtime.log";
    RuntimeLogger logger;
    require(logger.InitializeFile(path), "logger should initialize");
    logger.Info("unit-test message");
    logger.Error("unit-test error");
    logger.Close();

    std::ifstream file(path);
    require(file.is_open(), "log file should exist");
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    require(text.find("[INFO] unit-test message") != std::string::npos, "info message should be logged");
    require(text.find("[ERROR] unit-test error") != std::string::npos, "error message should be logged");
}
```

Add includes:

```cpp
#include <fstream>
#include <iterator>
```

- [ ] **Step 2: Run/rebuild tests to verify RED**

Run:

```powershell
cmd.exe /c "call C:\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 >nul && C:\BuildTools\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build E:\Programming\AI-Aimbot\cVersion\build_codex --target ControlAlgorithmTests"
```

Expected: compile failure because `RuntimeLogger.h` does not exist.

- [ ] **Step 3: Implement `RuntimeLogger.h`**

Create lightweight header:

```cpp
#pragma once

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

class RuntimeLogger {
public:
    bool InitializeFile(const std::string& logFilePath) {
        if (logFilePath.empty()) return false;
        std::filesystem::path path(logFilePath);
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }
        m_path = path.string();
        m_file.open(m_path, std::ios::out | std::ios::trunc);
        return m_file.is_open();
    }

    void Info(const std::string& message) { Write("INFO", message); }
    void Warn(const std::string& message) { Write("WARN", message); }
    void Error(const std::string& message) { Write("ERROR", message); }

    void Close() {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_file.is_open()) m_file.close();
    }

    const std::string& Path() const { return m_path; }

private:
    void Write(const char* level, const std::string& message) {
        const std::string line = Timestamp() + " [" + level + "] " + message;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_file.is_open()) {
                m_file << line << std::endl;
            }
        }
        std::cout << line << std::endl;
    }

    static std::string Timestamp() {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_s(&tm, &t);
        std::ostringstream ss;
        ss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
        return ss.str();
    }

    std::mutex m_mutex;
    std::ofstream m_file;
    std::string m_path;
};
```

- [ ] **Step 4: Add logger to runtime startup**

In `main.cpp`:

```cpp
#include <filesystem>
#include "RuntimeLogger.h"
```

After parsing args:

```cpp
RuntimeLogger logger;
if (!runtimeArgs.logFilePath.empty()) {
    if (!logger.InitializeFile(runtimeArgs.logFilePath)) {
        std::cout << "Failed to open structured runtime log: " << runtimeArgs.logFilePath << std::endl;
    }
} else if (!runtimeArgs.logDir.empty()) {
    const auto fallbackLog = (std::filesystem::path(runtimeArgs.logDir) / "runtime_latest.log").string();
    if (!logger.InitializeFile(fallbackLog)) {
        std::cout << "Failed to open structured runtime log: " << fallbackLog << std::endl;
    }
}
logger.Info("Runtime process starting");
logger.Info("Config path: " + runtimeArgs.configPath);
logger.Info("Runtime log path: " + logger.Path());
```

Log major milestones:

```cpp
logger.Info("Model: " + modelPath);
logger.Info("Screen: " + std::to_string(screenW) + "x" + std::to_string(screenH));
logger.Info("Capture region: " + std::to_string(captureW) + "x" + std::to_string(captureH));
logger.Info("Initialization complete");
logger.Info("Runtime config reloaded");
logger.Info("Runtime shutting down");
```

Log failures before returns:

```cpp
logger.Error("Failed to init grabber");
logger.Error("Failed to init detector");
logger.Error("Failed to init overlay");
```

- [ ] **Step 5: Add FPS summary logging without spamming**

Where FPS is already computed/printed, log once per second or existing print interval:

```cpp
logger.Info("FPS=" + std::to_string(fps) + " detections=" + std::to_string(detections.size()));
```

If per-second logs are too noisy during play, use five-second interval:

```cpp
if (std::chrono::duration<float>(now - lastPrintTime).count() >= 5.0f) { ... }
```

- [ ] **Step 6: Rebuild and run tests**

Run:

```powershell
cmd.exe /c "call C:\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 >nul && C:\BuildTools\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build E:\Programming\AI-Aimbot\cVersion\build_codex --target ControlAlgorithmTests"
cVersion\build_codex\ControlAlgorithmTests.exe
```

Expected: tests pass.

- [ ] **Step 7: Commit**

```powershell
git add cVersion/src/RuntimeLogger.h cVersion/src/main.cpp cVersion/tests/ControlAlgorithmTests.cpp
git commit -m "feat: add structured runtime logging"
```

---

### Task 7: Make `show_overlay` Control Real Screen Drawing

**Files:**
- Modify: `cVersion/src/Overlay.cpp`

- [ ] **Step 1: Inspect drawing path**

Confirm `Overlay::Render()` still calls `DrawESP()` unconditionally.

Run:

```powershell
rg -n "DrawESP\\(|show_overlay" cVersion\src\Overlay.cpp cVersion\src\Config.h cVersion\src\ConfigIO.h
```

Expected: `show_overlay` exists in config, but `Render()` does not gate drawing.

- [ ] **Step 2: Gate ESP drawing**

In `Overlay::Render()`, replace:

```cpp
DrawESP();
```

with:

```cpp
if (Config.show_overlay) {
    DrawESP();
}
```

Do not destroy or hide the overlay window when disabled; keep the transparent frame alive so turning it back on is instant.

- [ ] **Step 3: Build C++ runtime**

Run:

```powershell
cmd.exe /c "call C:\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 >nul && C:\BuildTools\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build E:\Programming\AI-Aimbot\cVersion\build_codex"
```

Expected: build succeeds.

- [ ] **Step 4: Commit**

```powershell
git add cVersion/src/Overlay.cpp
git commit -m "fix: honor screen overlay visibility setting"
```

---

### Task 8: Update `run.bat` To Preserve New Argument Contract And Avoid Hidden Pauses

**Files:**
- Modify: `cVersion/run.bat`

- [ ] **Step 1: Confirm pass-through behavior**

Current script ends with:

```bat
"%EXE%" %*
```

This already forwards args. Keep it.

- [ ] **Step 2: Remove hidden `pause` from missing-exe path**

Replace the missing executable block:

```bat
if not exist "%EXE%" (
    echo AI_Aimbot_CPP.exe not found. Build cVersion first.
    pause
    exit /b 1
)
```

with:

```bat
if not exist "%EXE%" (
    echo AI_Aimbot_CPP.exe not found. Build cVersion first.
    exit /b 1
)
```

Reason: the panel launches this script hidden. A `pause` would leave an invisible stuck `cmd.exe` process instead of a clear startup failure in the log.

- [ ] **Step 3: Add startup echo for logs**

Add before launching:

```bat
echo Launching "%EXE%" %*
echo Working directory: "%CD%"
```

This makes `runtime_stdout_latest.log` useful even if C++ exits before structured logger initializes.

- [ ] **Step 4: Build not required, smoke with help-style args**

Do not run the real runtime just for this task unless the user is not gaming and approves. The script is pass-through only.

- [ ] **Step 5: Commit**

```powershell
git add cVersion/run.bat
git commit -m "chore: log runtime launch command"
```

---

### Task 9: Panel Log Display And Developer Debug UX

**Files:**
- Modify: `desktop/AimbotControlPanel/src/MainWindow.cs`
- Modify: `desktop/AimbotControlPanel/src/UiText.cs`

- [ ] **Step 1: Add log status fields**

In `BuildPreviewPanel()` near runtime status, add:

```csharp
stack.Children.Add(SectionTitle(UiText.RuntimeLogs, "#71717a"));
_logStatus = MonoText("", "#71717a", 11);
_logStatus.TextWrapping = TextWrapping.Wrap;
stack.Children.Add(_logStatus);
```

- [ ] **Step 2: Update log status text**

In `UpdatePreviewAndStatus()`:

```csharp
if (_logStatus != null)
{
    var logs = _runtimeController.LastLogPaths;
    _logStatus.Text = logs == null
        ? UiText.RuntimeNotStarted
        : "stdout: " + logs.StdoutLatestPath + "\nstderr: " + logs.StderrLatestPath + "\nruntime: " + logs.RuntimeLogPath;
}
```

- [ ] **Step 3: Add log folder button**

Add button near start/stop row:

```csharp
row.Children.Add(Button(UiText.OpenLogFolder, "#111827", "#d4d4d8", OpenLogFolder));
```

Add method:

```csharp
private void OpenLogFolder()
{
    Directory.CreateDirectory(_paths.PanelLogDir);
    Process.Start(new ProcessStartInfo
    {
        FileName = _paths.PanelLogDir,
        UseShellExecute = true
    });
}
```

- [ ] **Step 4: Build panel**

Run:

```powershell
desktop\AimbotControlPanel\build.bat
```

Expected: build succeeds.

- [ ] **Step 5: Manual smoke test**

Only when the user is not using the PC for gaming:

```powershell
desktop\AimbotControlPanel\run.bat
```

Expected:
- No black console appears for the runtime after clicking start.
- Runtime status changes to `UiText.RuntimeStarting`, then `UiText.RuntimeRunning` if initialization succeeds.
- Log paths appear in the right panel.
- `desktop\AimbotControlPanel\logs\runtime_stdout_latest.log` is created.
- If TensorRT/model initialization fails, the stderr/runtime logs show why.

- [ ] **Step 6: Commit**

```powershell
git add desktop/AimbotControlPanel/src/MainWindow.cs desktop/AimbotControlPanel/src/UiText.cs
git commit -m "feat: expose runtime logs in control panel"
```

---

### Task 10: Full V1 Verification

**Files:**
- Test/build outputs only.

- [ ] **Step 1: Run C# tests**

Run:

```powershell
desktop\AimbotControlPanel\build_tests.bat
```

Expected: all tests pass.

- [ ] **Step 2: Build C# panel**

Run:

```powershell
desktop\AimbotControlPanel\build.bat
```

Expected: `desktop\AimbotControlPanel\bin\AimbotControlPanel.exe` exists.

- [ ] **Step 3: Build C++ runtime**

Run:

```powershell
cmd.exe /c "call C:\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 >nul && C:\BuildTools\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build E:\Programming\AI-Aimbot\cVersion\build_codex"
```

Expected: `cVersion\build_codex\AI_Aimbot_CPP.exe` rebuilds successfully.

- [ ] **Step 4: Run C++ control tests**

Run:

```powershell
cVersion\build_codex\ControlAlgorithmTests.exe
```

Expected: all control/runtime lightweight tests pass.

- [ ] **Step 5: Runtime launch smoke**

Only run when the user confirms the machine is free:

```powershell
desktop\AimbotControlPanel\run.bat
```

Then click the start runtime button (`UiText.StartAimbot`).

Expected:
- No standalone black console remains visible.
- The runtime process appears in Task Manager or `Get-Process AI_Aimbot_CPP`.
- Panel status updates within one second.
- Logs appear in `desktop\AimbotControlPanel\logs`.
- Screen overlay appears when `UiText.ScreenOverlayTitle` is enabled and at least one overlay sub-option is enabled.

- [ ] **Step 6: Config hot reload smoke**

With runtime running:
- Toggle the center marker setting.
- Click the save button (`UiText.Save`).
- Wait up to one second.

Expected:
- C++ log contains `Runtime config reloaded`.
- Center marker visibility changes without restarting.

- [ ] **Step 7: Restart-bound setting smoke**

Change model selection.

Expected:
- UI should indicate selected model is saved.
- Runtime uses new model only after stop/start.
- This is acceptable for v1.

---

### Task 11: V2 Named Pipe IPC Design Stub

**Files:**
- Create: `docs/runtime-ipc-protocol.md`

- [ ] **Step 1: Write protocol document**

Create a minimal protocol doc:

```markdown
# Runtime IPC Protocol

Transport: Windows Named Pipe.
Encoding: UTF-8 JSON lines.

Panel -> Runtime:
- ApplyConfig
- ToggleOverlay
- Shutdown
- RequestStatus

Runtime -> Panel:
- Ready
- InitFailed
- Status
- ConfigApplied
- Error
```

- [ ] **Step 2: Define status payload**

Include:

```json
{
  "type": "Status",
  "fps": 144.2,
  "detections": 3,
  "aimingActive": false,
  "overlayVisible": true,
  "modelPath": "E:\\Programming\\AI-Aimbot\\models\\hpre_yolo11s_640_stage2_fp16.engine",
  "lockedTrackId": 12
}
```

- [ ] **Step 3: Do not implement IPC yet**

IPC should be a follow-up after v1 logging/status is stable. This avoids mixing launch stabilization with protocol work.

- [ ] **Step 4: Commit**

```powershell
git add docs/runtime-ipc-protocol.md
git commit -m "docs: outline runtime ipc protocol"
```

---

## Notes For Implementers

- Do not auto-start training or model export during this work.
- Do not remove the transparent overlay window; only gate ESP drawing.
- Do not reintroduce the old in-game ImGui settings menu.
- Treat `model_path`, TensorRT engine changes, and capture dimensions as restart-bound in v1.
- Keep logs plain text and easy to inspect first. Do not add a logging framework dependency.
- Keep C# source and build scripts UTF-8. The existing `build.bat` and `build_tests.bat` use `/codepage:65001`; preserve that so Chinese UI strings do not become mojibake.
- The current repo has many untracked/generated files. Before committing, inspect `git status --short` and stage only files touched by each task.
- If a runtime smoke test would interfere with gameplay or GPU memory, stop and ask before launching.
