# 运动平滑与控制解耦实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**目标：** 让鼠标控制输出从 YOLO 检测帧率中解耦出来，用更小、更稳定、更可控的运动步长输出，解决大误差时单次控制量过大、蓝点/控制输出段落感明显、MAKCU 通讯能力不确定的问题。

**架构：** YOLO 检测和目标跟踪只负责生产“最新目标快照”；独立控制线程按照当前输出通道可承受的安全 tick 消费这个目标快照。Bezier 负责运动路径形状，MotionStepper/MotionLimiter 负责小步输出、最大步长、速度限制、加速度限制；tick 不暴露给普通用户，而是根据 MAKCU/Win32 输出耗时自动决定。

**技术栈：** C++17, TensorRT runtime, DXGI capture, Win32 thread/timing, existing CMake/Ninja build, existing WPF desktop control panel, existing `ControlAlgorithmTests` and `ControlRuntimeTests`.

---

## 范围

本计划不修改检测模型、TensorRT engine、DXGI 截图方式、目标 ID 跟踪策略、MAKCU 协议实现本身。当前 timing log 显示，在有效截图帧里 `detect` 平均约 5-6ms，`capture` 平均约 1.7-1.9ms，tracker/control/output 本身很小。也就是说，识别速度不是这次改动的主战场；这次先解决“控制输出如何更平滑、更高频、更不被检测帧率卡住”。

分两阶段实现：

1. 增加可单元测试的运动平滑基础组件。
2. 把鼠标输出移动到独立控制线程，并根据输出通道实测延迟自动决定安全 tick。

## 文件结构

- 修改： `E:\Programming\AI-Aimbot\cVersion\src\Config.h`
  增加控制循环、平滑度、运动限制配置。
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\ConfigIO.h`
  持久化和读取新增配置。
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\src\AimbotConfig.cs`
  桌面软件配置模型同步新增字段。
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\src\MainWindow.cs`
  增加中文 UI 控件和解释。
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\tests\ConfigTests.cs`
  覆盖新增配置的读写往返。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\MotionTuning.h`
  把用户面对的 `aim_smoothness` 映射成步长、速度、加速度、路径分段数。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\MotionLimiter.h`
  限制每步最大位移、最大速度、最大加速度。
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\BezierMotionPlanner.h`
  改成支持分步消费和目标变化时稳定重规划。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\MotionStepper.h`
  按控制线程 tick 消费 Bezier/线性路径，输出每个小步。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\AimbotControlEngine.h`
  从 `main.cpp` 的 `AimbotController` 中抽出纯控制算法，方便测试。
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\MouseOutput.h`
  给 `MouseOutputRouter` 增加必要的线程安全保护。
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\MouseOutput.cpp`
  让 `movePixels`, `configure`, `connectNow`, `drainEvents`, `statusText` 可被主线程和控制线程安全调用。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\OutputTiming.h`
  统计鼠标输出耗时，基于 P95 延迟决定 `effectiveTickMs`。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\ControlLoop.h`
  定义控制线程、目标快照、控制线程统计信息。
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\ControlLoop.cpp`
  实现控制线程生命周期、目标快照消费、输出调度。
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\main.cpp`
  检测循环只发布最新目标快照，不再直接在检测帧里移动鼠标。
- 修改： `E:\Programming\AI-Aimbot\cVersion\CMakeLists.txt`
  编译新增 `.cpp` 文件，测试目标链接新增组件。
- 修改： `E:\Programming\AI-Aimbot\cVersion\tests\ControlAlgorithmTests.cpp`
  增加运动限制、路径分步、控制引擎的确定性测试。
- 修改： `E:\Programming\AI-Aimbot\cVersion\tests\ControlRuntimeTests.cpp`
  增加配置、输出计时、控制线程生命周期测试。

## 运行模型

检测循环保持原来的职责：

```text
DXGI capture -> TensorRT Detect -> RobustTargetTracker -> latest target snapshot -> overlay
```

控制循环独立运行：

```text
按照输出通道安全 tick 运行；输出延迟允许时通常为 2ms
读取最新目标快照
计算当前瞄准点误差
PID 计算期望位移
Bezier/MotionStepper 生成路径小步
MotionLimiter 限制最大步长/速度/加速度
累积并量化 residual
MouseOutputRouter 输出鼠标移动
测量输出耗时
更新 effectiveTickMs
```

当目标无效、热键松开、aimbot 关闭、窗口无效、或者误差落入死区时，控制线程必须重置 PID、路径规划、运动限制器和亚像素 residual。

## 新配置默认值

用户主要调“平滑度”，不要让用户直接调控制线程 tick。tick 是工程内部值：默认目标 2ms，但会根据 MAKCU/Win32 实际输出耗时自动抬高。

```cpp
bool control_loop_enabled = true;
int aim_smoothness = 50;                 // 1=快但更有段落感，100=慢但更丝滑
float motion_max_step_px = 6.0f;         // 默认由 smoothness 派生；后续可作为高级项
float motion_near_max_step_px = 2.5f;    // 近距离最大步长
float motion_near_radius_px = 40.0f;
float motion_max_speed_px_s = 1800.0f;
float motion_max_accel_px_s2 = 24000.0f;
int motion_steps = 12;
float motion_replan_threshold_px = 35.0f;
float motion_replan_blend = 0.35f;
float lock_start_max_error_px = 0.0f;    // 0 表示关闭起锁最大误差限制
```

内部 tick 常量：

```cpp
static constexpr int CONTROL_LOOP_TARGET_TICK_MS = 2;
static constexpr int CONTROL_LOOP_MIN_TICK_MS = 1;
static constexpr int CONTROL_LOOP_MAX_TICK_MS = 10;
```

实际 tick 计算：

```text
effectiveTickMs = clamp(
    max(CONTROL_LOOP_TARGET_TICK_MS, ceil(outputLatencyP95Ms * 1.25)),
    CONTROL_LOOP_MIN_TICK_MS,
    CONTROL_LOOP_MAX_TICK_MS
)
```

输出样本不足时先使用 2ms。日志和底栏状态需要显示 `effectiveTickMs`, `outputAvgMs`, `outputP95Ms`, `outputOverruns`，用于判断 MAKCU 当前通讯是否跟得上。

初始平滑度映射：

```text
smoothness 10: max_step=10px, near_step=5px,   steps=6,  max_speed=2800px/s, max_accel=40000px/s2
smoothness 50: max_step=6px,  near_step=2.5px, steps=12, max_speed=1800px/s, max_accel=24000px/s2
smoothness 90: max_step=2.5px, near_step=1px,  steps=24, max_speed=900px/s,  max_accel=10000px/s2
```

限制器必须限制向量长度，而不是分别限制 X/Y，否则斜向移动会比水平移动更快。

旧 Bezier 字段继续可用：

```cpp
bezier_enabled
bezier_duration_ms
bezier_curve_strength
bezier_replan_threshold
```

新的 max step/speed/accel 即使在 Bezier 关闭时也要生效，因为它们本质上是控制安全限制，不只是曲线效果。

---

### 任务 1： 配置和桌面 UI 接线

**文件：**
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\Config.h`
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\ConfigIO.h`
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\src\AimbotConfig.cs`
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\src\MainWindow.cs`
- 测试： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\tests\ConfigTests.cs`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlRuntimeTests.cpp`

- [ ] **步骤 1： 写桌面配置往返失败测试**

在 `ConfigTests.cs` 的 `IniRoundTripPersistsEveryEditableValue()` 中加入：

```csharp
config.ControlLoopEnabled = true;
config.AimSmoothness = 50;
config.MotionMaxStepPx = 6.0f;
config.MotionNearMaxStepPx = 2.5f;
config.MotionNearRadiusPx = 40.0f;
config.MotionMaxSpeedPxS = 1800.0f;
config.MotionMaxAccelPxS2 = 24000.0f;
config.MotionSteps = 12;
config.MotionReplanThresholdPx = 35.0f;
config.MotionReplanBlend = 0.35f;
config.LockStartMaxErrorPx = 220.0f;
```

并断言这些字段能 round-trip：

```csharp
AssertEqual(config.ControlLoopEnabled, loaded.ControlLoopEnabled, "control loop");
AssertEqual(config.AimSmoothness, loaded.AimSmoothness, "aim smoothness");
AssertNear(config.MotionMaxStepPx, loaded.MotionMaxStepPx, "max step");
AssertNear(config.MotionNearMaxStepPx, loaded.MotionNearMaxStepPx, "near max step");
AssertNear(config.MotionNearRadiusPx, loaded.MotionNearRadiusPx, "near radius");
AssertNear(config.MotionMaxSpeedPxS, loaded.MotionMaxSpeedPxS, "max speed");
AssertNear(config.MotionMaxAccelPxS2, loaded.MotionMaxAccelPxS2, "max accel");
AssertEqual(config.MotionSteps, loaded.MotionSteps, "motion steps");
AssertNear(config.MotionReplanThresholdPx, loaded.MotionReplanThresholdPx, "motion replan threshold");
AssertNear(config.MotionReplanBlend, loaded.MotionReplanBlend, "motion replan blend");
AssertNear(config.LockStartMaxErrorPx, loaded.LockStartMaxErrorPx, "lock start max error");
```

- [ ] **步骤 2： 运行桌面测试确认 RED**

运行：

```powershell
E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\build_tests.bat
```

预期： 编译失败，因为 `AimbotConfig` 还没有新增属性。

- [ ] **步骤 3： 写 C++ 配置读取失败测试**

在 `ControlRuntimeTests.cpp` 中加入：

```cpp
void motionControlConfigLoads() {
    const char* path = "control_runtime_motion_config.ini";
    {
        std::ofstream file(path);
        file << "[ControlStability]\n";
        file << "control_loop_enabled=1\n";
        file << "aim_smoothness=50\n";
        file << "motion_max_step_px=6\n";
        file << "motion_near_max_step_px=2.5\n";
        file << "motion_near_radius_px=40\n";
        file << "motion_max_speed_px_s=1800\n";
        file << "motion_max_accel_px_s2=24000\n";
        file << "motion_steps=12\n";
        file << "motion_replan_threshold_px=35\n";
        file << "motion_replan_blend=0.35\n";
        file << "lock_start_max_error_px=220\n";
    }

    Config.control_loop_enabled = false;
    Config.aim_smoothness = 1;
    Config.motion_max_step_px = 0.0f;
    Config.motion_steps = 1;

    ConfigIO::Load(path);
    std::remove(path);

    require(Config.control_loop_enabled, "control loop should load");
    require(Config.aim_smoothness == 50, "aim smoothness should load");
    require(Config.motion_steps == 12, "motion steps should load");
    require(Config.motion_max_step_px == 6.0f, "max step should load");
}
```

注册到 `main()`。

- [ ] **步骤 4： 运行 C++ 测试确认 RED**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlRuntimeTests"
```

预期： 编译失败，因为 `GlobalConfig` 还没有新增字段。

- [ ] **步骤 5： 实现 C++ 配置字段**

在 `Config.h` 的控制稳定性区域加入字段。  
在 `ConfigIO.h` 的 `[ControlStability]` 区域加入 save/load。  
在 `NormalizeConfig()` 中 clamp：

```cpp
Config.aim_smoothness = std::max(1, std::min(Config.aim_smoothness, 100));
Config.motion_max_step_px = std::max(0.0f, Config.motion_max_step_px);
Config.motion_near_max_step_px = std::max(0.0f, Config.motion_near_max_step_px);
Config.motion_near_radius_px = std::max(1.0f, Config.motion_near_radius_px);
Config.motion_max_speed_px_s = std::max(0.0f, Config.motion_max_speed_px_s);
Config.motion_max_accel_px_s2 = std::max(0.0f, Config.motion_max_accel_px_s2);
Config.motion_steps = std::max(1, std::min(Config.motion_steps, 80));
Config.motion_replan_threshold_px = std::max(0.0f, Config.motion_replan_threshold_px);
Config.motion_replan_blend = std::max(0.0f, std::min(Config.motion_replan_blend, 1.0f));
Config.lock_start_max_error_px = std::max(0.0f, Config.lock_start_max_error_px);
```

- [ ] **步骤 6： 实现桌面配置字段和 UI**

在 `AimbotConfig.cs` 加属性、默认值、INI load/save。  
在 `MainWindow.cs` 加中文控件：

```csharp
Toggle("高频控制循环", "让鼠标输出独立于 YOLO 检测帧率", _config.ControlLoopEnabled, ...)
Slider("平滑度", "越低单步越长、吸附更快；越高单步越短、移动更丝滑", _config.AimSmoothness, 1, 100, 1, "", ...)
Slider("最大启动误差", "目标太远时不直接强拉；0 表示关闭", _config.LockStartMaxErrorPx, 0, 640, 10, "px", ...)
```

不要把 `effectiveTickMs` 做成普通滑块。它只显示在状态/日志中。

- [ ] **步骤 7： 跑测试确认 GREEN**

运行：

```powershell
E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\build_tests.bat
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlRuntimeTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlRuntimeTests.exe
```

预期： 桌面测试通过，`ControlRuntimeTests` 退出码为 0。

---

### 任务 2： 平滑度映射

**文件：**
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\MotionTuning.h`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlAlgorithmTests.cpp`

- [ ] **步骤 1： 写平滑度映射失败测试**

在 `ControlAlgorithmTests.cpp` 中加入：

```cpp
void smoothnessMapsToExpectedMotionRange() {
    auto fast = MotionTuningFromSmoothness(10);
    auto normal = MotionTuningFromSmoothness(50);
    auto smooth = MotionTuningFromSmoothness(90);

    require(fast.limiter.maxStepPx > normal.limiter.maxStepPx, "lower smoothness should move faster");
    require(normal.limiter.maxStepPx > smooth.limiter.maxStepPx, "higher smoothness should use smaller steps");
    require(fast.motionSteps < smooth.motionSteps, "higher smoothness should use more path steps");
}
```

- [ ] **步骤 2： 运行测试确认 RED**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlAlgorithmTests"
```

预期： 编译失败，因为 `MotionTuning.h` 不存在。

- [ ] **步骤 3： 实现 `MotionTuning.h`**

```cpp
struct MotionTuning {
    MotionLimiterConfig limiter;
    int motionSteps = 12;
    float replanThresholdPx = 35.0f;
    float replanBlend = 0.35f;
};

MotionTuning MotionTuningFromSmoothness(int smoothness);
```

实现要求：

- clamp `smoothness` 到 `[1, 100]`。
- 平滑度越低，`maxStepPx` 越大，吸附更快。
- 平滑度越高，`maxStepPx` 越小，路径步数越多。
- 初期使用线性插值即可，避免复杂曲线。

- [ ] **步骤 4： 跑测试确认 GREEN**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlAlgorithmTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlAlgorithmTests.exe
```

预期： `ControlAlgorithmTests` 通过。

---

### 任务 3： MotionLimiter

**文件：**
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\MotionLimiter.h`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlAlgorithmTests.cpp`

- [ ] **步骤 1： 写最大步长失败测试**

```cpp
void motionLimiterClampsVectorLength() {
    MotionLimiter limiter;
    MotionLimiterConfig config;
    config.maxStepPx = 5.0f;

    auto out = limiter.limit({30.0f, 40.0f}, config, 0.002f);

    require(nearlyEqual(length(out), 5.0f, 0.001f), "vector length should be clamped to max step");
}
```

- [ ] **步骤 2： 写近距离步长失败测试**

```cpp
void motionLimiterUsesNearTargetStep() {
    MotionLimiter limiter;
    MotionLimiterConfig config;
    config.maxStepPx = 8.0f;
    config.nearMaxStepPx = 2.0f;
    config.nearRadiusPx = 40.0f;

    auto out = limiter.limit({20.0f, 0.0f}, config, 0.002f);

    require(length(out) <= 2.01f, "near target should use smaller step");
}
```

- [ ] **步骤 3： 写速度和加速度失败测试**

```cpp
void motionLimiterAppliesSpeedAndAccelerationLimits() {
    MotionLimiter limiter;
    MotionLimiterConfig config;
    config.maxStepPx = 100.0f;
    config.maxSpeedPxS = 1000.0f;
    config.maxAccelPxS2 = 10000.0f;

    auto first = limiter.limit({100.0f, 0.0f}, config, 0.002f);
    auto second = limiter.limit({100.0f, 0.0f}, config, 0.002f);

    require(length(first) <= 0.021f, "first step should respect acceleration");
    require(length(second) <= 0.061f, "second step should still respect acceleration");
}
```

- [ ] **步骤 4： 运行测试确认 RED**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlAlgorithmTests"
```

预期： 编译失败，因为 `MotionLimiter` 不存在。

- [ ] **步骤 5： 实现 `MotionLimiter.h`**

```cpp
struct MotionVec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct MotionLimiterConfig {
    float maxStepPx = 6.0f;
    float nearMaxStepPx = 2.5f;
    float nearRadiusPx = 40.0f;
    float maxSpeedPxS = 1800.0f;
    float maxAccelPxS2 = 24000.0f;
};

class MotionLimiter {
public:
    MotionVec2 limit(MotionVec2 desired, const MotionLimiterConfig& config, float dtSeconds);
    void reset();
};
```

实现顺序：

1. 根据目标误差长度选择 `maxStepPx` 或 `nearMaxStepPx`。
2. 限制向量长度。
3. 用 `maxSpeedPxS * dtSeconds` 限制速度。
4. 用 `maxAccelPxS2 * dtSeconds` 限制速度变化量。
5. 保存上一帧输出速度。

- [ ] **步骤 6： 跑测试确认 GREEN**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlAlgorithmTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlAlgorithmTests.exe
```

预期： `ControlAlgorithmTests` 通过。

---

### 任务 4： Bezier 分步和 MotionStepper

**文件：**
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\BezierMotionPlanner.h`
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\MotionStepper.h`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlAlgorithmTests.cpp`

- [ ] **步骤 1： 写路径分步总和测试**

```cpp
void motionStepperSumMatchesDesiredMove() {
    MotionStepper stepper;
    MotionStepperConfig config;
    config.steps = 8;
    config.bezierEnabled = true;

    stepper.replan({80.0f, 0.0f}, config);

    MotionVec2 sum{};
    for (int i = 0; i < 8; ++i) {
        auto step = stepper.next();
        sum.x += step.x;
        sum.y += step.y;
    }

    require(nearlyEqual(sum.x, 80.0f, 0.5f), "step sum should match desired x");
    require(nearlyEqual(sum.y, 0.0f, 0.5f), "step sum should match desired y");
}
```

- [ ] **步骤 2： 写目标小幅变化不硬重置测试**

```cpp
void motionStepperBlendsSmallReplans() {
    MotionStepper stepper;
    MotionStepperConfig config;
    config.steps = 12;
    config.replanThresholdPx = 35.0f;
    config.replanBlend = 0.35f;

    stepper.replan({60.0f, 0.0f}, config);
    auto first = stepper.next();
    stepper.replan({64.0f, 2.0f}, config);
    auto second = stepper.next();

    require(length({second.x - first.x, second.y - first.y}) < 20.0f, "small replan should not jerk");
}
```

- [ ] **步骤 3： 运行测试确认 RED**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlAlgorithmTests"
```

预期： 编译失败，因为 `MotionStepper` 不存在或接口不匹配。

- [ ] **步骤 4： 实现 `MotionStepper.h`**

```cpp
struct MotionStepperConfig {
    int steps = 12;
    bool bezierEnabled = true;
    float curveStrength = 0.16f;
    float replanThresholdPx = 35.0f;
    float replanBlend = 0.35f;
};

class MotionStepper {
public:
    void replan(MotionVec2 desiredMove, const MotionStepperConfig& config);
    MotionVec2 next();
    bool empty() const;
    void reset();
};
```

实现要求：

- `steps` 最小为 1。
- Bezier 关闭时使用线性分步。
- Bezier 开启时生成曲线点，再把点差转换成每步增量。
- 目标变化小于 `replanThresholdPx` 时，用 `replanBlend` 混合当前剩余路径，避免突变。
- 目标变化很大时重新规划路径。

- [ ] **步骤 5： 跑测试确认 GREEN**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlAlgorithmTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlAlgorithmTests.exe
```

预期： `ControlAlgorithmTests` 通过。

---

### 任务 5： 抽出 AimbotControlEngine

**文件：**
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\AimbotControlEngine.h`
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\main.cpp`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlAlgorithmTests.cpp`

- [ ] **步骤 1： 写大 PID 输出被限制的失败测试**

```cpp
void controlEngineLimitsLargePidOutput() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.pidKp = 0.67f;
    config.pidKi = 0.0f;
    config.pidKd = 0.0f;
    config.pidMaxIntegral = 50.0f;
    config.pidMaxOutput = 100.0f;
    config.bezierEnabled = true;
    config.motionMaxStepPx = 6.0f;
    config.motionMaxSpeedPxS = 0.0f;
    config.motionMaxAccelPxS2 = 0.0f;

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 520.0f;
    snapshot.targetY = 320.0f;

    auto output = engine.update(snapshot, config, 0.002f);

    require(length({output.dx, output.dy}) <= 6.01f, "control engine should limit large PID output");
}
```

- [ ] **步骤 2： 写死区不输出测试**

```cpp
void controlEngineDeadzoneSuppressesOutput() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.deadzoneRadiusPx = 20.0f;

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 330.0f;
    snapshot.targetY = 320.0f;

    auto output = engine.update(snapshot, config, 0.002f);

    require(output.quantizedX == 0 && output.quantizedY == 0, "deadzone should suppress output");
}
```

- [ ] **步骤 3： 实现控制引擎最小接口**

```cpp
struct AimbotControlOutput {
    float dx = 0.0f;
    float dy = 0.0f;
    int quantizedX = 0;
    int quantizedY = 0;
    bool shouldOutput = false;
};

class AimbotControlEngine {
public:
    AimbotControlOutput update(const ControlTargetSnapshot& snapshot,
                               const AimbotControlEngineConfig& config,
                               float dtSeconds);
    void reset();
};
```

控制顺序：

1. 检查 snapshot 是否有效。
2. 计算 raw error。
3. 死区内直接返回 0，并保留/重置状态按当前逻辑决定；第一版建议 reset，避免积分残留。
4. PID 计算 desired move。
5. MotionTuning 派生限制参数。
6. MotionStepper 生成路径小步。
7. MotionLimiter 限制最终小步。
8. residual 累积小数，量化为整数输出。

- [ ] **步骤 4： 从 `main.cpp` 迁移旧控制逻辑**

把 PID、Bezier、deadzone、量化 residual 相关逻辑从 `AimbotController` 迁移进 `AimbotControlEngine`。  
保持旧配置字段语义不变，避免 UI 和配置文件断裂。

- [ ] **步骤 5： 跑测试和构建**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target AI_Aimbot_CPP ControlAlgorithmTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlAlgorithmTests.exe
```

预期： 构建通过，算法测试通过。

---

### 任务 6： MouseOutputRouter 线程安全

**文件：**
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\MouseOutput.h`
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\MouseOutput.cpp`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlRuntimeTests.cpp`

- [ ] **步骤 1： 写 configure/move/drain 顺序测试**

使用已有 fake serial port 和 fake Win32 output。测试流程：

1. 配置 MAKCU。
2. move 一次。
3. 重新配置 Win32。
4. move 一次。
5. drain events。
6. 确认没有丢失基本状态。

这不是完整并发压力测试，但能防止公开 API 在加锁时回归。

- [ ] **步骤 2： 实现最小锁保护**

在 `MouseOutputRouter` 中加入：

```cpp
#include <mutex>
mutable std::mutex m_mutex;
```

保护这些公开方法：

```cpp
configure()
movePixels()
movePixelsMakcuOnly()
connectNow()
drainEvents()
statusText()
```

不要在一个已加锁的公开方法中再调用另一个会加锁的公开方法。必要时拆出私有 `*_Locked` helper。

- [ ] **步骤 3： 运行 运行时测试**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target ControlRuntimeTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlRuntimeTests.exe
```

预期： 运行时测试 通过。

---

### 任务 7： OutputTiming 和 ControlLoop

**文件：**
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\OutputTiming.h`
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\ControlLoop.h`
- 新建： `E:\Programming\AI-Aimbot\cVersion\src\ControlLoop.cpp`
- 修改： `E:\Programming\AI-Aimbot\cVersion\CMakeLists.txt`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlRuntimeTests.cpp`

- [ ] **步骤 1： 写 OutputTiming 失败测试**

```cpp
void outputTimingChoosesSafeTickFromSlowOutput() {
    OutputTiming timing;
    OutputTimingConfig config;
    config.targetTickMs = 2;
    config.minTickMs = 1;
    config.maxTickMs = 10;
    config.safetyMultiplier = 1.25f;

    for (int i = 0; i < 64; ++i) {
        timing.observeOutputMs(0.20f);
    }
    require(timing.effectiveTickMs(config) == 2, "fast output should keep target tick");

    for (int i = 0; i < 64; ++i) {
        timing.observeOutputMs(2.40f);
    }
    require(timing.effectiveTickMs(config) >= 3, "slow output should raise effective tick");
}
```

- [ ] **步骤 2： 实现 `OutputTiming.h`**

```cpp
struct OutputTimingConfig {
    int targetTickMs = 2;
    int minTickMs = 1;
    int maxTickMs = 10;
    float safetyMultiplier = 1.25f;
};

class OutputTiming {
public:
    void observeOutputMs(float ms);
    float avgOutputMs() const;
    float p95OutputMs() const;
    int effectiveTickMs(const OutputTimingConfig& config) const;
    bool lastOutputOverran(int effectiveTickMs) const;
};
```

实现要求：

- 使用 128 个样本左右的 rolling buffer。
- 少于 16 个样本时返回 `targetTickMs`。
- P95 从样本拷贝排序后计算。
- `ceil(p95 * safetyMultiplier)` 后 clamp 到 `[minTickMs, maxTickMs]`。
- 只统计 `MouseOutputRouter::movePixels()` 的调用耗时。

- [ ] **步骤 3： 定义控制线程快照和配置**

在 `ControlLoop.h` 中：

```cpp
struct ControlTargetSnapshot {
    bool valid = false;
    bool aimingActive = false;
    bool hotkeyPressed = false;
    bool windowOk = false;
    float targetX = 0.0f;
    float targetY = 0.0f;
    float centerX = 0.0f;
    float centerY = 0.0f;
    float deadzoneRadiusPx = 0.0f;
    int trackId = -1;
};

struct ControlLoopConfig {
    bool enabled = true;
    OutputTimingConfig outputTiming;
};
```

- [ ] **步骤 4： 写控制线程生命周期测试**

```cpp
void controlLoopStartsAndStopsWithoutTarget() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    ControlLoopConfig config;
    config.enabled = true;
    loop.configure(config);
    loop.start();
    Sleep(20);
    loop.stop();

    require(win32.moves.empty(), "control loop should not output without target");
}
```

- [ ] **步骤 5： 实现 `ControlLoop`**

接口：

```cpp
class ControlLoop {
public:
    explicit ControlLoop(AimbotControlEngine* engine, MouseOutputRouter* mouseOutput);
    ~ControlLoop();
    void configure(const ControlLoopConfig& config);
    void start();
    void stop();
    void publishTarget(const ControlTargetSnapshot& snapshot);
    ControlLoopStats stats() const;
};
```

内部状态：

```cpp
std::thread m_thread;
std::atomic<bool> m_running{false};
mutable std::mutex m_mutex;
ControlTargetSnapshot m_latest;
OutputTiming m_outputTiming;
```

线程循环：

1. 根据 `effectiveTickMs` 用 `std::this_thread::sleep_until` 等到下一次 tick。
2. 加锁复制最新 target snapshot。
3. snapshot 无效时 reset engine 并 continue。
4. 调用 `AimbotControlEngine::update()` 得到一步输出。
5. 计时 `MouseOutputRouter::movePixels()`。
6. 把耗时喂给 `OutputTiming`。
7. 下一轮根据 P95 重新计算 `effectiveTickMs`。

- [ ] **步骤 6： 加入 CMake**

把 `src/ControlLoop.cpp` 加到主程序和需要它的测试目标中。

- [ ] **步骤 7： 构建确认**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target AI_Aimbot_CPP ControlRuntimeTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlRuntimeTests.exe
```

预期： 构建通过，运行时测试 通过。

---

### 任务 8： main.cpp 集成

**文件：**
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\main.cpp`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlAlgorithmTests.cpp`
- 测试： `E:\Programming\AI-Aimbot\cVersion\tests\ControlRuntimeTests.cpp`

- [ ] **步骤 1： 创建控制线程实例**

在 main 初始化阶段创建：

```cpp
AimbotControlEngine controlEngine;
ControlLoop controlLoop(&controlEngine, &mouseOutput);
controlLoop.configure(MakeControlLoopConfig(Config));
controlLoop.start();
```

- [ ] **步骤 2： 检测循环改成发布目标快照**

在每帧检测/跟踪后，不再直接 move mouse，而是：

```cpp
ControlTargetSnapshot snapshot;
snapshot.valid = targetValid;
snapshot.aimingActive = aimingActive;
snapshot.hotkeyPressed = hotkeyPressed;
snapshot.windowOk = windowOk;
snapshot.targetX = aimPoint.x;
snapshot.targetY = aimPoint.y;
snapshot.centerX = captureCenter.x;
snapshot.centerY = captureCenter.y;
snapshot.deadzoneRadiusPx = deadzoneRadius;
snapshot.trackId = trackId;
controlLoop.publishTarget(snapshot);
```

- [ ] **步骤 3： 配置 reload 时同步更新控制线程**

当桌面软件改配置并 reload 后：

```cpp
controlLoop.configure(MakeControlLoopConfig(Config));
controlEngine.configure(MakeControlEngineConfig(Config));
```

不要每帧重复 configure，只有配置变化时更新。

- [ ] **步骤 4： 无效状态发布空快照**

热键松开、aimbot 关闭、窗口无效、目标丢失、退出时：

```cpp
controlLoop.publishTarget(ControlTargetSnapshot{});
```

- [ ] **步骤 5： 退出时 stop 控制线程**

在所有退出路径中调用：

```cpp
controlLoop.stop();
```

覆盖 `END` 键退出、`WM_QUIT`、正常 return。

- [ ] **步骤 6： 构建主程序**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target AI_Aimbot_CPP"
```

预期： `AI_Aimbot_CPP` 构建通过。

---

### 任务 9： 调试日志、状态栏和性能计时

**文件：**
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\main.cpp`
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\ControlLoop.h`
- 修改： `E:\Programming\AI-Aimbot\cVersion\src\ControlLoop.cpp`
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\src\MainWindow.cs`

- [ ] **步骤 1： 增加 `ControlLoopStats`**

```cpp
struct ControlLoopStats {
    std::uint64_t ticks = 0;
    std::uint64_t outputs = 0;
    std::uint64_t outputOverruns = 0;
    float lastTickMs = 0.0f;
    float avgTickMs = 0.0f;
    float outputAvgMs = 0.0f;
    float outputP95Ms = 0.0f;
    int effectiveTickMs = 2;
    float lastOutputDx = 0.0f;
    float lastOutputDy = 0.0f;
    int lastQuantizedX = 0;
    int lastQuantizedY = 0;
    int lastTrackId = -1;
};
```

- [ ] **步骤 2： 扩展 `[TIMING]` 日志**

在 `debug_timing_output=1` 时加入：

```text
controlTicks
controlOutputs
controlAvgTick
effectiveTickMs
outputAvgMs
outputP95Ms
outputOverruns
lastMove
```

- [ ] **步骤 3： 扩展 `[CTRL]` 调试日志**

在 `debug_control_output=1` 时加入：

```text
preLimit=(x,y)
limited=(x,y)
controlLoop=1
effectiveTickMs=...
```

- [ ] **步骤 4： 桌面软件底栏状态显示**

在底栏指示器区域显示：

```text
控制循环: 开/关
输出通道: Win32/MAKCU
MAKCU: 已连接/未连接/连接中/错误
tick: effectiveTickMs
输出P95: outputP95Ms
overrun: outputOverruns
```

这些是状态，不做成普通可调参数。

- [ ] **步骤 5： 构建和烟测**

运行：

```powershell
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target AI_Aimbot_CPP"
E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\build.bat
```

预期： 主程序和桌面软件都构建通过。打开 timing log 后能看到：

```text
[TIMING] ... controlTicks=... effectiveTickMs=... outputP95Ms=...
[CTRL] ... limited=...
```

---

### 任务 10： 完整验证和运行调参

**文件：**
- 修改： `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\bin\AimbotControlPanel.exe` 通过重新构建生成
- Read: `E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\logs\runtime_stdout_latest.log`

- [ ] **步骤 1： 跑全部自动测试**

运行：

```powershell
E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\build_tests.bat
cmd /c ""C:\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >NUL && "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build E:\Programming\AI-Aimbot\cVersion\build --target AI_Aimbot_CPP ControlAlgorithmTests ControlRuntimeTests"
E:\Programming\AI-Aimbot\cVersion\build\ControlAlgorithmTests.exe
E:\Programming\AI-Aimbot\cVersion\build\ControlRuntimeTests.exe
```

预期：

```text
AimbotControlPanel tests passed
ControlAlgorithmTests passed
ControlRuntimeTests exits 0
AI_Aimbot_CPP builds successfully
```

- [ ] **步骤 2： 重建桌面软件**

如果桌面软件或后台 C++ 正在运行，先停掉由面板启动的 owned processes。然后运行：

```powershell
E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\build.bat
```

预期： 构建退出码为 0。

- [ ] **步骤 3： 手动性能检查**

启动桌面软件和后台 runtime，使用：

```text
debug_control_output=0
debug_timing_output=1
vsync_enabled=0
control_loop_enabled=1
aim_smoothness=50
motion_max_step_px=6
motion_near_max_step_px=2.5
motion_steps=12
```

收集 20-30 秒性能计时日志，然后关闭性能计时日志。

预期：

```text
detect/capture 耗时基本不变
controlTicks 独立于截图/检测帧增长
当 outputP95Ms 安全低于 2ms 时，effectiveTickMs 保持接近 2ms
当 MAKCU/串口输出延迟升高时，effectiveTickMs 自动升高
正常移动时 outputOverruns 保持低增长或不增长
输出步长低于配置限制
大误差时主观移动更顺滑
```

- [ ] **步骤 4： 手动游戏调参顺序**

按这个顺序调：

1. 先看 `outputP95Ms`, `effectiveTickMs`, `outputOverruns`。如果 overrun 持续增长，瓶颈是输出通道，不是平滑算法。
2. 调 `aim_smoothness`：跟枪太慢就降低，段落感明显就提高。
3. 调 `motion_near_max_step_px`：贴近目标时还抖就降低。
4. 调 `motion_steps`：路径不够丝滑就增加，拖尾太明显就降低。
5. 调 `bezier_curve_strength`：建议先保持 0.10-0.20。
6. 调 `motion_replan_threshold_px`：重规划带来顿挫就增大，目标变化响应太慢就减小。
7. 高级项才调 `motion_max_step_px`，用于改变 smoothness 映射的整体速度范围。

- [ ] **步骤 5： 收尾**

正式玩游戏前关闭：

```text
debug_control_output=0
debug_timing_output=0
```

在最终汇报中记录推荐默认值。如果需要补文档，写到：

```text
E:\Programming\AI-Aimbot\docs\motion-control-tuning.md
```

---

## 风险和缓解

- **风险：** 高频输出线程和配置 reload / MAKCU 重连抢资源。
  **缓解：** 先让 `MouseOutputRouter` 线程安全，再接入 `ControlLoop`。

- **风险：** 新 limiter 让瞄准变慢。
  **缓解：** 保留 `control_loop_enabled=0` 回退路径，并让平滑度映射初始值偏保守。

- **风险：** Bezier 重规划仍然造成顿挫。
  **缓解：** 增加 `MotionStepper`，用 `motion_replan_threshold_px` 和 `motion_replan_blend` 处理小变化。

- **风险：** tick 短于 MAKCU/串口实际吞吐，导致输出排队或成批爆发。
  **缓解：** 不把 tick 做成普通 UI 滑块；用输出 P95 延迟推导 `effectiveTickMs`，并记录输出 overrun。

- **风险：** 调试日志影响性能。
  **缓解：** 昂贵日志全部受 `debug_control_output` 或 `debug_timing_output` 控制，游戏时关闭。

- **风险：** 控制线程读取到半更新配置。
  **缓解：** 配置更新通过快照对象传入，控制线程内部复制快照，不直接散读全局 `Config`。

## 验收标准

- 新配置字段在 C++ 和桌面测试中都能 round-trip。
- `ControlAlgorithmTests` 覆盖 smoothness 映射、Bezier/路径分步、最大步长、近距离限制、速度限制、加速度限制、死区输出抑制。
- `ControlRuntimeTests` 覆盖配置读取、`OutputTiming`、`MouseOutputRouter` 基本线程安全、控制线程生命周期。
- `control_loop_enabled=1` 时，鼠标输出不再依赖每个 YOLO 检测帧都产生新结果。
- `[TIMING]` 能独立显示控制线程 tick/output 统计，不依赖 `captureOk`。
- `[TIMING]` 显示 `effectiveTickMs`, `outputAvgMs`, `outputP95Ms`, `outputOverruns`。
- 有效控制 tick 来自实测输出延迟，而不是永久硬编码。
- MAKCU 模式下不会出现持续增长的 output overrun。
- 大 PID 输出在到达 MAKCU/Win32 前被限制成小步运动。
- 现有 MAKCU 测试按钮和 Win32 fallback 仍然可用。
- 现有 overlay 显示仍然可用。
