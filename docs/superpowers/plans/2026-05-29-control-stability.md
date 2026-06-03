# Control Stability Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Stabilize aiming when YOLO detections flicker by adding target identity locking, adaptive aim-point filtering, and short Bezier mouse-output smoothing.

**Architecture:** Keep the existing single-process C++ app, but insert a new control-stability layer between YOLO detections and PID mouse output. The new layer uses ByteTrack-lite matching for target identity, One Euro filtering for noisy aim points, and a receding short Bezier planner for mouse deltas.

**Tech Stack:** C++17, OpenCV `cv::Rect`/`cv::Point2f`, CMake/Ninja, small assert-based C++ tests.

---

### Task 1: Add Algorithm Unit Tests

**Files:**
- Modify: `cVersion/CMakeLists.txt`
- Create: `cVersion/tests/ControlAlgorithmTests.cpp`

- [ ] Add a standalone test executable that does not link TensorRT.
- [ ] Cover target lock persistence, low-confidence matched updates, lost timeout, One Euro jump smoothing, and Bezier partial-step behavior.
- [ ] Run the target and verify it fails before implementation because the new headers do not exist.

### Task 2: Add Control-Stability Components

**Files:**
- Create: `cVersion/src/OneEuroFilter.h`
- Create: `cVersion/src/RobustTargetTracker.h`
- Create: `cVersion/src/BezierMotionPlanner.h`

- [ ] Implement scalar/point One Euro filtering with reset and runtime parameter updates.
- [ ] Implement a lightweight detection tracker with active-target lock bonus, low-confidence matched updates, and short lost-target hold.
- [ ] Implement a short Bezier motion planner that returns incremental mouse deltas and replans when the target delta moves enough.
- [ ] Run the algorithm test target until it passes.

### Task 3: Wire Into Main Control Loop

**Files:**
- Modify: `cVersion/src/Config.h`
- Modify: `cVersion/src/ConfigIO.h`
- Modify: `cVersion/src/InputController.h`
- Modify: `cVersion/src/Overlay.cpp`
- Modify: `cVersion/src/main.cpp`

- [ ] Add runtime config fields for robust tracking, One Euro filtering, Bezier smoothing, and debug output.
- [ ] Save/load those fields in the INI helper.
- [ ] Add overlay controls under a new control-stability section.
- [ ] Replace the default Kalman-first path with robust tracker + One Euro; keep the old Kalman path available when robust tracking is disabled.
- [ ] Add subpixel mouse residual accumulation so Bezier micro-steps are not rounded away.

### Task 4: Verify Build

**Files:**
- `cVersion/build`

- [ ] Reconfigure CMake if needed.
- [ ] Build `ControlAlgorithmTests`.
- [ ] Run `ControlAlgorithmTests`.
- [ ] Build `AI_Aimbot_CPP`.
