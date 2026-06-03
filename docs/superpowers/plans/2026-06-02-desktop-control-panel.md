# Desktop Control Panel Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the in-game ImGui settings menu with a Windows desktop control panel that matches the provided `uiux` design direction and adds model selection.

**Architecture:** Keep `AI_Aimbot_CPP.exe` as the runtime core for capture, TensorRT inference, target control, and transparent overlay drawing. Add a separate WPF/.NET Framework desktop app built with the local `csc.exe`, because this machine has no .NET SDK. Configuration is shared through the existing `aimbot_config.ini`; most settings hot-reload, while model changes take effect on next launch or when launching from the panel.

**Tech Stack:** C++17/CMake/Ninja for the runtime, C# WPF code-first UI compiled by .NET Framework `csc.exe`, INI file sharing, existing TensorRT `.engine` models.

---

### Task 1: C# Config And Model Tests

**Files:**
- Create: `desktop/AimbotControlPanel/tests/ConfigTests.cs`
- Create: `desktop/AimbotControlPanel/build_tests.bat`

- [ ] **Step 1: Write failing tests**
  Cover INI round-trip for `model_path`, config defaults, model scanning from known folders, and hotkey/mode value persistence.

- [ ] **Step 2: Run tests to verify they fail**
  Run: `desktop\AimbotControlPanel\build_tests.bat`
  Expected: compile failure because production classes do not exist yet.

### Task 2: Shared C# Configuration Layer

**Files:**
- Create: `desktop/AimbotControlPanel/src/AimbotConfig.cs`
- Create: `desktop/AimbotControlPanel/src/AppPaths.cs`
- Create: `desktop/AimbotControlPanel/src/IniDocument.cs`
- Create: `desktop/AimbotControlPanel/src/ModelScanner.cs`

- [ ] **Step 1: Implement minimal classes**
  Parse and write the same INI keys used by `cVersion/src/ConfigIO.h`, plus `[Model] model_path=...`.

- [ ] **Step 2: Run tests**
  Run: `desktop\AimbotControlPanel\build_tests.bat`
  Expected: tests pass.

### Task 3: Desktop Control Panel UI

**Files:**
- Create: `desktop/AimbotControlPanel/src/Program.cs`
- Create: `desktop/AimbotControlPanel/src/MainWindow.cs`
- Create: `desktop/AimbotControlPanel/build.bat`
- Create: `desktop/AimbotControlPanel/run.bat`

- [ ] **Step 1: Build code-first WPF layout**
  Use the `uiux/src/app/App.tsx` structure: header actions, telemetry/sidebar tabs, central setting cards, HUD preview, and model manager.

- [ ] **Step 2: Wire controls**
  Controls edit `AimbotConfig`, save to the runtime config file, scan `.engine` models, and launch `cVersion/run.bat` with the selected engine.

- [ ] **Step 3: Build**
  Run: `desktop\AimbotControlPanel\build.bat`
  Expected: `desktop\AimbotControlPanel\bin\AimbotControlPanel.exe` is created.

### Task 4: Runtime Core Integration

**Files:**
- Modify: `cVersion/src/Config.h`
- Modify: `cVersion/src/ConfigIO.h`
- Modify: `cVersion/src/main.cpp`
- Modify: `cVersion/src/Overlay.cpp`

- [ ] **Step 1: Add model path config**
  Add `Config.model_path`; load/save it; select model from command line first, config second, default fallback third.

- [ ] **Step 2: Remove in-game settings menu behavior**
  Start overlay as input-through, remove `P` menu toggling, and stop `Overlay::Render()` from calling `DrawMenu()`.

- [ ] **Step 3: Add lightweight hot reload**
  Periodically reload `aimbot_config.ini` so desktop changes affect control parameters while the runtime is open. Keep model/capture changes restart-bound.

### Task 5: Verification

**Files:**
- Test/build outputs only.

- [ ] **Step 1: Run C# tests**
  Run: `desktop\AimbotControlPanel\build_tests.bat`
  Expected: all tests pass.

- [ ] **Step 2: Build C# panel**
  Run: `desktop\AimbotControlPanel\build.bat`
  Expected: executable exists.

- [ ] **Step 3: Run C++ tests and build**
  Run: `cVersion\build_codex\ControlAlgorithmTests.exe`
  Run: `cmake --build cVersion/build_codex`
  Expected: tests pass and `AI_Aimbot_CPP.exe` rebuilds.
