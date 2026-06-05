using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;

namespace AimbotControlPanel.Tests
{
    internal static class ConfigTests
    {
        [STAThread]
        private static int Main()
        {
            var tests = new List<Action>
            {
                ChineseUiTextProvidesRequiredLabels,
                ParameterHelpUsesExplicitTextAndFallback,
                AutoFireDefaultsAndRoundTrip,
                IniRoundTripPersistsModelAndControlValues,
                ControlOutputRoundTripPersistsMakcuValues,
                IniRoundTripPersistsEveryEditableValue,
                ConfigSaveOmitsDeprecatedMotionKeysButKeepsNewControls,
                AimFilterModeRoundTripAndLegacyMigration,
                ConfigSaveUsesAtomicTempFileCleanup,
                MakcuBackendTestRequestPersistsAndIncrements,
                RuntimeLogPathsCreateStableLatestAndLaunchSpecificFiles,
                RuntimeLauncherStartsHiddenAndWritesLogs,
                RuntimeLauncherDirectExecutableIsManagedProcess,
                RuntimeLauncherCompatibilityOverloadKeepsModelPositional,
                EmbeddedRuntimeCacheNameUsesRuntimeHash,
                RuntimeStatusInspectorReportsRuntimeCoreIdentity,
                RuntimeProcessControllerFormatsStatus,
                RuntimeProcessControllerMatchesCachedRuntimeNames,
                RuntimeProcessControllerExposesApplicationExitCleanup,
                RuntimeStatusInspectorReportsMakcuConnectionFromLog,
                ModelScannerFindsEngineFilesInExpectedFolders,
                ModelScannerPrefersHumanoidPretrainAsDefault,
                AppPathsFindsRepoRootFromNestedDirectory
            };

            var failures = 0;
            foreach (var test in tests)
            {
                try
                {
                    test();
                    Console.WriteLine("PASS " + test.Method.Name);
                }
                catch (Exception ex)
                {
                    failures++;
                    Console.WriteLine("FAIL " + test.Method.Name);
                    Console.WriteLine(ex.GetType().Name + ": " + ex.Message);
                }
            }

            Console.WriteLine(failures == 0 ? "AimbotControlPanel tests passed" : failures.ToString(CultureInfo.InvariantCulture) + " test(s) failed");
            return failures == 0 ? 0 : 1;
        }

        private static void IniRoundTripPersistsModelAndControlValues()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");

            var config = AimbotConfig.CreateDefault();
            config.ModelPath = @"E:\Programming\AI-Aimbot\models\hpre_yolo11s_640_stage2_fp16.engine";
            config.AimbotEnabled = false;
            config.AimbotHotkey = 0x02;
            config.TargetSelectionMode = 2;
            config.AimOffsetY = 0.33f;
            config.PidKp = 1.23f;
            config.TrackerRequireReleaseToReacquire = true;
            config.ShowDetectionRange = false;

            ConfigStore.Save(path, config);
            var loaded = ConfigStore.Load(path);

            AssertEqual(config.ModelPath, loaded.ModelPath, "model path");
            AssertEqual(false, loaded.AimbotEnabled, "aimbot enabled");
            AssertEqual(0x02, loaded.AimbotHotkey, "hotkey");
            AssertEqual(2, loaded.TargetSelectionMode, "target mode");
            AssertNear(0.33f, loaded.AimOffsetY, "aim offset");
            AssertNear(1.23f, loaded.PidKp, "pid kp");
            AssertEqual(true, loaded.TrackerRequireReleaseToReacquire, "require release");
            AssertEqual(false, loaded.ShowDetectionRange, "show range");
        }

        private static void ChineseUiTextProvidesRequiredLabels()
        {
            AssertEqual("NexusAimbot 控制台", UiText.WindowTitle, "window title");
            AssertEqual("保存", UiText.Save, "save");
            AssertEqual("加载", UiText.Load, "load");
            AssertEqual("重置", UiText.Reset, "reset");
            AssertEqual("核心", UiText.CoreTab, "core tab");
            AssertEqual("稳定性", UiText.StabilityTab, "stability tab");
            AssertEqual("高级", UiText.AdvancedTab, "advanced tab");
            AssertEqual("模型", UiText.ModelTab, "model tab");
            AssertEqual("启动瞄准程序", UiText.StartAimbot, "start aimbot");
            AssertEqual("停止瞄准程序", UiText.StopAimbot, "stop aimbot");
            AssertEqual("HUD 预览（仅界面预览）", UiText.HudPreviewTitle, "hud preview title");
            AssertEqual("屏幕 Overlay", UiText.ScreenOverlayTitle, "screen overlay title");
            AssertEqual("未保存", UiText.Unsaved, "unsaved");
        }

        private static void ParameterHelpUsesExplicitTextAndFallback()
        {
            var shortText = "同一目标跨帧关联的最大像素距离。";
            var explicitText = ParameterHelp.Build("匹配距离", shortText);
            AssertNotEqual(shortText, explicitText, "tooltip should be more detailed than visible copy");
            AssertContains(explicitText, "调大", "detailed parameter help should explain increase impact");
            AssertContains(explicitText, "调小", "detailed parameter help should explain decrease impact");

            var toggleShortText = "在屏幕 overlay 上绘制模型检测框和跟踪框";
            var toggleHelp = ParameterHelp.Build("显示识别框", toggleShortText);
            AssertNotEqual(toggleShortText, toggleHelp, "toggle tooltip should be more detailed than visible copy");
            AssertContains(toggleHelp, "开启", "toggle parameter help should explain enabled impact");
            AssertContains(toggleHelp, "关闭", "toggle parameter help should explain disabled impact");

            var fallback = ParameterHelp.Build("垂直同步", "");
            AssertContains(fallback, "垂直同步", "fallback should mention parameter label");
        }

        private static void ControlOutputRoundTripPersistsMakcuValues()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            var config = AimbotConfig.CreateDefault();

            config.ControlBackend = 1;
            config.MakcuPort = "COM7";
            config.MakcuBaud = 921600;
            config.MakcuProtocol = 1;
            config.MakcuMoveSegments = 4;
            config.MakcuFallbackToWin32 = false;
            config.MakcuReconnectIntervalMs = 1500;
            config.MakcuLogIo = true;

            ConfigStore.Save(path, config);
            var loaded = ConfigStore.Load(path);

            AssertEqual(config.ControlBackend, loaded.ControlBackend, "control backend");
            AssertEqual(config.MakcuPort, loaded.MakcuPort, "makcu port");
            AssertEqual(config.MakcuBaud, loaded.MakcuBaud, "makcu baud");
            AssertEqual(0, loaded.MakcuProtocol, "reserved makcu protocol should normalize to ASCII");
            AssertEqual(config.MakcuMoveSegments, loaded.MakcuMoveSegments, "makcu segments");
            AssertEqual(config.MakcuFallbackToWin32, loaded.MakcuFallbackToWin32, "makcu fallback");
            AssertEqual(config.MakcuReconnectIntervalMs, loaded.MakcuReconnectIntervalMs, "makcu reconnect");
            AssertEqual(config.MakcuLogIo, loaded.MakcuLogIo, "makcu log io");
        }

        private static void AutoFireDefaultsAndRoundTrip()
        {
            var defaults = AimbotConfig.CreateDefault();
            AssertEqual(true, defaults.AutoFireEnabled, "auto fire default enabled");
            AssertEqual(0x04, defaults.AutoFireHotkey, "auto fire default hotkey");

            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            var config = AimbotConfig.CreateDefault();
            config.AutoFireEnabled = false;
            config.AutoFireHotkey = 0x05;

            ConfigStore.Save(path, config);
            var loaded = ConfigStore.Load(path);

            AssertEqual(false, loaded.AutoFireEnabled, "auto fire enabled");
            AssertEqual(0x05, loaded.AutoFireHotkey, "auto fire hotkey");
        }

        private static void IniRoundTripPersistsEveryEditableValue()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            var config = AimbotConfig.CreateDefault();

            config.ModelPath = Path.Combine(temp, "selected.engine");
            config.ConfThreshold = 0.61f;
            config.IouThreshold = 0.42f;
            config.AgnosticNms = true;
            config.CaptureWidth = 800;
            config.CaptureHeight = 720;
            config.AimbotEnabled = false;
            config.AimbotHotkey = 0x05;
            config.AutoFireEnabled = true;
            config.AutoFireHotkey = 0x04;
            config.RequireForeground = false;
            config.AimOffsetY = 0.44f;
            config.TargetSelectionMode = 1;
            config.TargetClassFilter = 2;
            config.ControlBackend = 1;
            config.MakcuPort = "COM9";
            config.MakcuBaud = 2000000;
            config.MakcuProtocol = 1;
            config.MakcuMoveSegments = 6;
            config.MakcuFallbackToWin32 = false;
            config.MakcuReconnectIntervalMs = 1750;
            config.MakcuLogIo = true;
            config.PidKp = 2.1f;
            config.PidKi = 0.22f;
            config.PidKd = 0.33f;
            config.PidMaxIntegral = 66.0f;
            config.PidMaxOutput = 77.0f;
            config.KalmanMaxLostTime = 0.88f;
            config.KalmanResetThreshold = 188.0f;
            config.KalmanMaxSpeed = 2888.0f;
            config.KalmanProcessNoise = 0.123f;
            config.KalmanMeasurementNoise = 1.23f;
            config.RobustTrackingEnabled = false;
            config.AimFilterMode = 2;
            config.TrackerLowConfThreshold = 0.07f;
            config.TrackerMatchDistance = 99.0f;
            config.TrackerMaxLostTime = 0.36f;
            config.TrackerActiveBonus = 0.78f;
            config.TrackerSwitchMargin = 0.19f;
            config.TrackerStrictLock = false;
            config.TrackerRequireReleaseToReacquire = false;
            config.OneEuroEnabled = false;
            config.OneEuroMinCutoff = 3.3f;
            config.OneEuroBeta = 0.12f;
            config.OneEuroDCutoff = 4.4f;
            config.BezierEnabled = false;
            config.BezierCurveStrength = 0.67f;
            config.ControlLoopEnabled = true;
            config.AimSmoothness = 50;
            config.LockStartMaxErrorPx = 220.0f;
            config.DebugControlOutput = true;
            config.DebugTimingOutput = true;
            config.ShowOverlay = false;
            config.ShowFov = false;
            config.ShowBox = false;
            config.ShowLine = false;
            config.ShowFps = false;
            config.ShowTrackingInfo = false;
            config.ShowDetectionRange = false;
            config.DetectionRangePx = 333;
            config.VsyncEnabled = false;
            config.ToggleAimbotKey = 0x52;

            ConfigStore.Save(path, config);
            var loaded = ConfigStore.Load(path);

            AssertEqual(config.ModelPath, loaded.ModelPath, "model");
            AssertNear(config.ConfThreshold, loaded.ConfThreshold, "conf");
            AssertNear(config.IouThreshold, loaded.IouThreshold, "iou");
            AssertEqual(config.AgnosticNms, loaded.AgnosticNms, "agnostic");
            AssertEqual(config.CaptureWidth, loaded.CaptureWidth, "capture width");
            AssertEqual(config.CaptureHeight, loaded.CaptureHeight, "capture height");
            AssertEqual(config.AimbotEnabled, loaded.AimbotEnabled, "aimbot");
            AssertEqual(config.AimbotHotkey, loaded.AimbotHotkey, "hotkey");
            AssertEqual(config.AutoFireEnabled, loaded.AutoFireEnabled, "auto fire");
            AssertEqual(config.AutoFireHotkey, loaded.AutoFireHotkey, "auto fire hotkey");
            AssertEqual(config.RequireForeground, loaded.RequireForeground, "foreground");
            AssertNear(config.AimOffsetY, loaded.AimOffsetY, "aim offset");
            AssertEqual(config.TargetSelectionMode, loaded.TargetSelectionMode, "target mode");
            AssertEqual(config.TargetClassFilter, loaded.TargetClassFilter, "class filter");
            AssertEqual(config.ControlBackend, loaded.ControlBackend, "control backend");
            AssertEqual(config.MakcuPort, loaded.MakcuPort, "makcu port");
            AssertEqual(config.MakcuBaud, loaded.MakcuBaud, "makcu baud");
            AssertEqual(0, loaded.MakcuProtocol, "reserved makcu protocol should normalize to ASCII");
            AssertEqual(config.MakcuMoveSegments, loaded.MakcuMoveSegments, "makcu segments");
            AssertEqual(config.MakcuFallbackToWin32, loaded.MakcuFallbackToWin32, "makcu fallback");
            AssertEqual(config.MakcuReconnectIntervalMs, loaded.MakcuReconnectIntervalMs, "makcu reconnect");
            AssertEqual(config.MakcuLogIo, loaded.MakcuLogIo, "makcu log io");
            AssertNear(config.PidKp, loaded.PidKp, "pid kp");
            AssertNear(config.PidKi, loaded.PidKi, "pid ki");
            AssertNear(config.PidKd, loaded.PidKd, "pid kd");
            AssertNear(config.PidMaxIntegral, loaded.PidMaxIntegral, "pid integral");
            AssertNear(config.PidMaxOutput, loaded.PidMaxOutput, "pid output");
            AssertNear(config.KalmanMaxLostTime, loaded.KalmanMaxLostTime, "kalman lost");
            AssertNear(config.KalmanResetThreshold, loaded.KalmanResetThreshold, "kalman reset");
            AssertNear(config.KalmanMaxSpeed, loaded.KalmanMaxSpeed, "kalman speed");
            AssertNear(config.KalmanProcessNoise, loaded.KalmanProcessNoise, "kalman q");
            AssertNear(config.KalmanMeasurementNoise, loaded.KalmanMeasurementNoise, "kalman r");
            AssertEqual(2, loaded.AimFilterMode, "aim filter mode");
            AssertEqual(false, loaded.OneEuroEnabled, "kalman filter mode should disable one euro");
            AssertNear(config.TrackerLowConfThreshold, loaded.TrackerLowConfThreshold, "low conf");
            AssertNear(config.TrackerMatchDistance, loaded.TrackerMatchDistance, "match distance");
            AssertNear(config.TrackerMaxLostTime, loaded.TrackerMaxLostTime, "tracker lost");
            AssertNear(config.TrackerActiveBonus, loaded.TrackerActiveBonus, "active bonus");
            AssertNear(config.TrackerSwitchMargin, loaded.TrackerSwitchMargin, "switch margin");
            AssertEqual(config.TrackerStrictLock, loaded.TrackerStrictLock, "strict lock");
            AssertEqual(config.TrackerRequireReleaseToReacquire, loaded.TrackerRequireReleaseToReacquire, "release reacquire");
            AssertEqual(config.OneEuroEnabled, loaded.OneEuroEnabled, "one euro");
            AssertNear(config.OneEuroMinCutoff, loaded.OneEuroMinCutoff, "min cutoff");
            AssertNear(config.OneEuroBeta, loaded.OneEuroBeta, "beta");
            AssertNear(config.OneEuroDCutoff, loaded.OneEuroDCutoff, "d cutoff");
            AssertEqual(config.BezierEnabled, loaded.BezierEnabled, "bezier");
            AssertNear(config.BezierCurveStrength, loaded.BezierCurveStrength, "bezier strength");
            AssertEqual(config.ControlLoopEnabled, loaded.ControlLoopEnabled, "control loop");
            AssertEqual(config.AimSmoothness, loaded.AimSmoothness, "aim smoothness");
            AssertNear(config.LockStartMaxErrorPx, loaded.LockStartMaxErrorPx, "lock start max error");
            AssertEqual(config.DebugControlOutput, loaded.DebugControlOutput, "debug");
            AssertEqual(config.DebugTimingOutput, loaded.DebugTimingOutput, "timing debug");
            AssertEqual(config.ShowOverlay, loaded.ShowOverlay, "show overlay");
            AssertEqual(config.ShowFov, loaded.ShowFov, "show fov");
            AssertEqual(config.ShowBox, loaded.ShowBox, "show box");
            AssertEqual(config.ShowLine, loaded.ShowLine, "show line");
            AssertEqual(config.ShowFps, loaded.ShowFps, "show fps");
            AssertEqual(config.ShowTrackingInfo, loaded.ShowTrackingInfo, "tracking info");
            AssertEqual(config.ShowDetectionRange, loaded.ShowDetectionRange, "range");
            AssertEqual(config.DetectionRangePx, loaded.DetectionRangePx, "range px");
            AssertEqual(config.VsyncEnabled, loaded.VsyncEnabled, "vsync");
            AssertEqual(config.ToggleAimbotKey, loaded.ToggleAimbotKey, "toggle key");
        }

        private static void AimFilterModeRoundTripAndLegacyMigration()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            var config = AimbotConfig.CreateDefault();

            config.AimFilterMode = 2;
            config.OneEuroEnabled = true;
            ConfigStore.Save(path, config);

            var text = File.ReadAllText(path);
            AssertContains(text, "aim_filter_mode=2", "saved aim filter mode");
            AssertDoesNotContain(text, "robust_tracking_enabled", "saved config should not expose removed old tracker switch");

            var loaded = ConfigStore.Load(path);
            AssertEqual(2, loaded.AimFilterMode, "loaded Kalman aim filter mode");
            AssertEqual(false, loaded.OneEuroEnabled, "Kalman mode should make One Euro inactive");

            File.WriteAllText(path,
                "[ControlStability]\n" +
                "one_euro_enabled=0\n");
            var legacyOff = ConfigStore.Load(path);
            AssertEqual(0, legacyOff.AimFilterMode, "legacy one_euro_enabled=0 should migrate to off mode");

            File.WriteAllText(path,
                "[ControlStability]\n" +
                "one_euro_enabled=1\n");
            var legacyOneEuro = ConfigStore.Load(path);
            AssertEqual(1, legacyOneEuro.AimFilterMode, "legacy one_euro_enabled=1 should migrate to One Euro mode");
        }

        private static void ConfigSaveOmitsDeprecatedMotionKeysButKeepsNewControls()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            var config = AimbotConfig.CreateDefault();

            config.AimSmoothness = 25;
            config.BezierCurveStrength = 0.33f;
            config.BezierDurationMs = 99.0f;
            config.BezierReplanThreshold = 77.0f;
            config.MotionAdvancedOverrideEnabled = true;
            config.MotionMaxStepPx = 6.0f;
            config.MotionNearMaxStepPx = 2.5f;
            config.MotionNearRadiusPx = 40.0f;
            config.MotionMaxSpeedPxS = 1800.0f;
            config.MotionMaxAccelPxS2 = 24000.0f;
            config.MotionSteps = 12;
            config.MotionReplanThresholdPx = 35.0f;
            config.MotionReplanBlend = 0.35f;

            ConfigStore.Save(path, config);
            var text = File.ReadAllText(path);

            AssertContains(text, "aim_smoothness=25", "saved aim smoothness");
            AssertContains(text, "bezier_curve_strength=", "saved Bezier curve strength");
            AssertDoesNotContain(text, "bezier_duration_ms", "deprecated Bezier duration");
            AssertDoesNotContain(text, "bezier_replan_threshold", "deprecated Bezier replan threshold");
            AssertDoesNotContain(text, "motion_advanced_override_enabled", "deprecated motion override");
            AssertDoesNotContain(text, "motion_max_step_px", "deprecated max step");
            AssertDoesNotContain(text, "motion_near_max_step_px", "deprecated near max step");
            AssertDoesNotContain(text, "motion_near_radius_px", "deprecated near radius");
            AssertDoesNotContain(text, "motion_max_speed_px_s", "deprecated max speed");
            AssertDoesNotContain(text, "motion_max_accel_px_s2", "deprecated max accel");
            AssertDoesNotContain(text, "motion_steps", "deprecated motion steps");
            AssertDoesNotContain(text, "motion_replan_threshold_px", "deprecated motion replan threshold");
            AssertDoesNotContain(text, "motion_replan_blend", "deprecated motion replan blend");
            AssertDoesNotContain(text, "toggle_menu_key", "deprecated in-game menu key");

            File.WriteAllText(path,
                "[ControlStability]\n" +
                "aim_smoothness=40\n" +
                "bezier_duration_ms=99\n" +
                "bezier_replan_threshold=77\n" +
                "motion_advanced_override_enabled=1\n" +
                "motion_max_step_px=6\n" +
                "motion_steps=12\n");
            var loaded = ConfigStore.Load(path);
            AssertEqual(40, loaded.AimSmoothness, "legacy file should still load current smoothness");
            AssertNear(99.0f, loaded.BezierDurationMs, "legacy Bezier duration should still load");
            AssertNear(77.0f, loaded.BezierReplanThreshold, "legacy Bezier replan should still load");
            AssertEqual(true, loaded.MotionAdvancedOverrideEnabled, "legacy motion override should still load");
            AssertNear(6.0f, loaded.MotionMaxStepPx, "legacy max step should still load");
            AssertEqual(12, loaded.MotionSteps, "legacy motion steps should still load");
        }

        private static void ModelScannerFindsEngineFilesInExpectedFolders()
        {
            var root = CreateTempDir();
            var modelDir = Path.Combine(root, "models");
            var buildCodexModels = Path.Combine(root, "cVersion", "build_codex", "models");
            var buildModels = Path.Combine(root, "cVersion", "build", "models");
            Directory.CreateDirectory(modelDir);
            Directory.CreateDirectory(buildCodexModels);
            Directory.CreateDirectory(buildModels);

            File.WriteAllText(Path.Combine(modelDir, "a.engine"), "");
            File.WriteAllText(Path.Combine(buildCodexModels, "b.engine"), "");
            File.WriteAllText(Path.Combine(buildModels, "c.engine"), "");
            File.WriteAllText(Path.Combine(buildModels, "source.onnx"), "");
            File.WriteAllText(Path.Combine(buildModels, "not-a-model.txt"), "");

            var models = ModelScanner.Scan(root);

            AssertEqual(3, models.Count, "model count");
            AssertEqual("a.engine", models[0].FileName, "first model sorted");
            AssertEqual(".engine", models[0].Extension, "extension");
            AssertEqual("c.engine", models[2].FileName, "third model sorted");
        }

        private static void ConfigSaveUsesAtomicTempFileCleanup()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            File.WriteAllText(path, "old=1");

            var config = AimbotConfig.CreateDefault();
            config.ModelPath = Path.Combine(temp, "model.engine");
            ConfigStore.Save(path, config);

            var text = File.ReadAllText(path);
            if (!text.Contains("[Model]") || !text.Contains("model_path=" + config.ModelPath))
            {
                throw new InvalidOperationException("saved file missing model section");
            }

            var leftovers = Directory.GetFiles(temp, "*.tmp");
            AssertEqual(0, leftovers.Length, "leftover temp files");
        }

        private static void MakcuBackendTestRequestPersistsAndIncrements()
        {
            var temp = CreateTempDir();
            var path = Path.Combine(temp, "aimbot_config.ini");
            var config = AimbotConfig.CreateDefault();

            config.ControlBackend = 0;
            config.MakcuTestNonce = 41;
            config.RequestMakcuBackendTestMove(20, 0);

            AssertEqual(1, config.ControlBackend, "backend test should force MAKCU backend");
            AssertEqual(42, config.MakcuTestNonce, "backend test nonce should increment");
            AssertEqual(20, config.MakcuTestDx, "backend test dx");
            AssertEqual(0, config.MakcuTestDy, "backend test dy");

            ConfigStore.Save(path, config);
            var loaded = ConfigStore.Load(path);

            AssertEqual(42, loaded.MakcuTestNonce, "loaded backend test nonce");
            AssertEqual(20, loaded.MakcuTestDx, "loaded backend test dx");
            AssertEqual(0, loaded.MakcuTestDy, "loaded backend test dy");
        }

        private static void RuntimeLogPathsCreateStableLatestAndLaunchSpecificFiles()
        {
            var root = CreateTempDir();
            var logDir = Path.Combine(root, "desktop", "AimbotControlPanel", "logs");
            var now = new DateTime(2026, 6, 2, 12, 30, 45);

            var paths = RuntimeLogPaths.Create(logDir, now);
            var secondLaunchPaths = RuntimeLogPaths.Create(logDir, now);

            AssertEqual(logDir, paths.DirectoryPath, "log dir");
            AssertEqual(Path.Combine(logDir, "runtime_stdout_latest.log"), paths.StdoutLatestPath, "stdout latest");
            AssertEqual(Path.Combine(logDir, "runtime_stderr_latest.log"), paths.StderrLatestPath, "stderr latest");
            AssertStartsWith(Path.Combine(logDir, "runtime_20260602_123045_"), paths.RuntimeLogPath, "runtime structured log prefix");
            AssertEndsWith(".log", paths.RuntimeLogPath, "runtime structured log suffix");
            AssertNotEqual(paths.RuntimeLogPath, secondLaunchPaths.RuntimeLogPath, "same-second runtime structured log uniqueness");
        }

        private static void RuntimeLauncherStartsHiddenAndWritesLogs()
        {
            var root = CreateTempDir();
            var runBat = Path.Combine(root, "cVersion", "run.bat");
            Directory.CreateDirectory(Path.GetDirectoryName(runBat));
            File.WriteAllText(runBat, "@echo off");

            var model = Path.Combine(root, "models", "hpre_yolo11s_640_stage2_fp16.engine");
            Directory.CreateDirectory(Path.GetDirectoryName(model));
            File.WriteAllText(model, "");

            var configPath = Path.Combine(root, "desktop", "AimbotControlPanel", "aimbot_config.ini");
            var logDir = Path.Combine(root, "desktop", "AimbotControlPanel", "logs");
            var runtimeLog = Path.Combine(logDir, "runtime_20260602_123045.log");
            var stdoutLog = Path.Combine(logDir, "runtime_stdout_latest.log");
            var stderrLog = Path.Combine(logDir, "runtime_stderr_latest.log");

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

        private static void RuntimeLauncherDirectExecutableIsManagedProcess()
        {
            var root = CreateTempDir();
            var runtimeExe = Path.Combine(root, "runtime", "AI_Aimbot_CPP.exe");
            Directory.CreateDirectory(Path.GetDirectoryName(runtimeExe));
            File.WriteAllText(runtimeExe, "");

            var model = Path.Combine(root, "models", "hpre_yolo11s_640_stage2_fp16.engine");
            Directory.CreateDirectory(Path.GetDirectoryName(model));
            File.WriteAllText(model, "");

            var configPath = Path.Combine(root, "config", "aimbot_config.ini");
            var logDir = Path.Combine(root, "logs");
            var runtimeLog = Path.Combine(logDir, "runtime.log");
            var stdoutLog = Path.Combine(logDir, "stdout.log");
            var stderrLog = Path.Combine(logDir, "stderr.log");

            var info = RuntimeLauncher.CreateDirectStartInfo(runtimeExe, model, configPath, logDir, runtimeLog, stdoutLog, stderrLog, root);

            AssertEqual(runtimeExe, info.FileName, "direct runtime executable");
            AssertDoesNotContain(Path.GetFileName(info.FileName).ToLowerInvariant(), "cmd.exe", "direct launch should not use cmd wrapper");
            AssertEqual(false, info.UseShellExecute, "direct shell execute");
            AssertEqual(true, info.CreateNoWindow, "direct hidden console");
            AssertEqual(true, info.RedirectStandardOutput, "direct stdout redirected");
            AssertEqual(true, info.RedirectStandardError, "direct stderr redirected");
            AssertContains(info.Arguments, "--model \"" + model + "\"", "direct model arg");
            AssertContains(info.Arguments, "--config \"" + configPath + "\"", "direct config arg");
            AssertContains(info.Arguments, "--log-dir \"" + logDir + "\"", "direct log dir arg");
            AssertContains(info.Arguments, "--log-file \"" + runtimeLog + "\"", "direct runtime log arg");
        }

        private static void RuntimeLauncherCompatibilityOverloadKeepsModelPositional()
        {
            var root = CreateTempDir();
            var runBat = Path.Combine(root, "cVersion", "run.bat");
            Directory.CreateDirectory(Path.GetDirectoryName(runBat));
            File.WriteAllText(runBat, "@echo off");

            var model = Path.Combine(root, "models", "hpre_yolo11s_640_stage2_fp16.engine");
            Directory.CreateDirectory(Path.GetDirectoryName(model));
            File.WriteAllText(model, "");

            var stdoutLog = Path.Combine(Path.GetDirectoryName(runBat), "logs", "runtime_stdout_latest.log");
            var stderrLog = Path.Combine(Path.GetDirectoryName(runBat), "logs", "runtime_stderr_latest.log");

            var info = RuntimeLauncher.CreateStartInfo(runBat, model);

            AssertEqual("cmd.exe", Path.GetFileName(info.FileName).ToLowerInvariant(), "launcher path");
            AssertEqual(false, info.UseShellExecute, "shell execute");
            AssertEqual(true, info.CreateNoWindow, "hidden console");
            AssertContains(info.Arguments, "\"" + runBat + "\" \"" + model + "\"", "positional model arg");
            AssertDoesNotContain(info.Arguments, "--model", "named model arg");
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

        private static void EmbeddedRuntimeCacheNameUsesRuntimeHash()
        {
            var hash = "7C0B25CC758C6C4005E659CB6851EB2FF5D5F6ADB0F29D7F89A44158973E4BA1";

            var fileName = EmbeddedRuntime.CacheFileNameForHash(hash);

            AssertEqual("AI_Aimbot_CPP_7C0B25CC.exe", fileName, "runtime cache file should use short runtime hash");
        }

        private static void RuntimeStatusInspectorReportsRuntimeCoreIdentity()
        {
            var embedded = new RuntimeExecutableInfo(
                @"E:\Programming\AI-Aimbot\desktop\AimbotControlPanel\runtime-cache\AI_Aimbot_CPP_7C0B25CC.exe",
                RuntimeExecutableInfo.EmbeddedSource,
                "7C0B25CC758C6C4005E659CB6851EB2FF5D5F6ADB0F29D7F89A44158973E4BA1");

            var embeddedStatus = RuntimeStatusInspector.DescribeRuntimeCore(embedded);
            AssertContains(embeddedStatus.Text, "内置", "embedded runtime core status text");
            AssertContains(embeddedStatus.Text, "7C0B25CC", "embedded runtime core short hash");
            AssertEqual("#22d3ee", embeddedStatus.Color, "embedded runtime core color");

            var external = new RuntimeExecutableInfo(
                @"E:\Programming\AI-Aimbot\cVersion\build_codex\AI_Aimbot_CPP.exe",
                RuntimeExecutableInfo.ExternalSource,
                "A939E71CE1CD330C58F9C80D7A1104C4CE90284603F76D789DA1F1CA7B16593E");

            var externalStatus = RuntimeStatusInspector.DescribeRuntimeCore(external);
            AssertContains(externalStatus.Text, "外部", "external runtime core status text");
            AssertContains(externalStatus.Text, "A939E71C", "external runtime core short hash");
            AssertEqual("#fbbf24", externalStatus.Color, "external runtime core color");
        }

        private static void RuntimeProcessControllerFormatsStatus()
        {
            AssertEqual(UiText.RuntimeStopped, RuntimeProcessController.FormatStatus(RuntimeState.Stopped), "offline");
            AssertEqual(UiText.RuntimeStarting, RuntimeProcessController.FormatStatus(RuntimeState.Starting), "starting");
            AssertEqual(UiText.RuntimeRunning, RuntimeProcessController.FormatStatus(RuntimeState.Running), "running");
            AssertEqual(UiText.RuntimeExited, RuntimeProcessController.FormatStatus(RuntimeState.Exited), "exited");
        }

        private static void RuntimeProcessControllerMatchesCachedRuntimeNames()
        {
            AssertEqual(true, RuntimeProcessController.IsRuntimeProcessName("AI_Aimbot_CPP"), "plain runtime process");
            AssertEqual(true, RuntimeProcessController.IsRuntimeProcessName("AI_Aimbot_CPP_639161124809382210"), "cached runtime process");
            AssertEqual(false, RuntimeProcessController.IsRuntimeProcessName("AimbotControlPanel"), "panel process");
            AssertEqual(false, RuntimeProcessController.IsRuntimeProcessName("notepad"), "unrelated process");
        }

        private static void RuntimeProcessControllerExposesApplicationExitCleanup()
        {
            var controller = new RuntimeProcessController();
            var stopped = controller.StopForApplicationExit();

            AssertEqual(0, stopped, "no runtime processes should be stopped in a clean test environment");
            AssertEqual(RuntimeState.Stopped, controller.State, "application exit cleanup should leave controller stopped");
        }

        private static void RuntimeStatusInspectorReportsMakcuConnectionFromLog()
        {
            var temp = CreateTempDir();
            var logPath = Path.Combine(temp, "runtime.log");
            var config = AimbotConfig.CreateDefault();
            config.ControlBackend = 1;
            config.MakcuPort = "COM7";
            config.MakcuBaud = 921600;

            File.WriteAllText(logPath, "[WARN] Control output: MAKCU serial opened: COM7 baud=921600\n");
            var connected = RuntimeStatusInspector.DescribeMakcu(config, RuntimeState.Running, logPath);
            AssertContains(connected.Text, "已连接", "makcu connected text");
            AssertEqual("#34d399", connected.Color, "makcu connected color");

            File.WriteAllText(logPath, "[WARN] Control output: MAKCU write failed: fake serial error\n[WARN] Control output: MAKCU fallback to Win32: fake serial error\n");
            var fallback = RuntimeStatusInspector.DescribeMakcu(config, RuntimeState.Running, logPath);
            AssertContains(fallback.Text, "回退 Win32", "makcu fallback text");
            AssertEqual("#fbbf24", fallback.Color, "makcu fallback color");

            config.MakcuPort = "";
            var missingPort = RuntimeStatusInspector.DescribeMakcu(config, RuntimeState.Running, logPath);
            AssertContains(missingPort.Text, "未配置串口", "makcu missing port text");
            AssertEqual("#fb7185", missingPort.Color, "makcu missing port color");
        }

        private static void ModelScannerPrefersHumanoidPretrainAsDefault()
        {
            var root = CreateTempDir();
            var modelDir = Path.Combine(root, "models");
            Directory.CreateDirectory(modelDir);
            var yolo = Path.Combine(modelDir, "yolo11s.engine");
            var hpre = Path.Combine(modelDir, "hpre_yolo11s_640_stage2_fp16.engine");
            File.WriteAllText(yolo, "");
            File.WriteAllText(hpre, "");

            var selected = ModelScanner.ResolveDefaultModel(root, "");

            AssertEqual(Path.GetFullPath(hpre), Path.GetFullPath(selected), "preferred default model");
        }

        private static void AppPathsFindsRepoRootFromNestedDirectory()
        {
            var root = CreateTempDir();
            Directory.CreateDirectory(Path.Combine(root, "cVersion"));
            Directory.CreateDirectory(Path.Combine(root, "models"));
            File.WriteAllText(Path.Combine(root, "cVersion", "run.bat"), "@echo off");

            var nested = Path.Combine(root, "desktop", "AimbotControlPanel", "bin");
            Directory.CreateDirectory(nested);

            var resolved = AppPaths.FindRepoRoot(nested);
            AssertEqual(Path.GetFullPath(root), Path.GetFullPath(resolved), "repo root");
        }

        private static string CreateTempDir()
        {
            var dir = Path.Combine(Path.GetTempPath(), "aimbot_panel_tests_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(dir);
            return dir;
        }

        private static void AssertEqual<T>(T expected, T actual, string label)
        {
            if (!EqualityComparer<T>.Default.Equals(expected, actual))
            {
                throw new InvalidOperationException(label + ": expected <" + expected + "> got <" + actual + ">");
            }
        }

        private static void AssertNotEqual<T>(T unexpected, T actual, string label)
        {
            if (EqualityComparer<T>.Default.Equals(unexpected, actual))
            {
                throw new InvalidOperationException(label + ": expected not to equal <" + unexpected + ">");
            }
        }

        private static void AssertContains(string text, string expected, string label)
        {
            if (text == null || !text.Contains(expected))
            {
                throw new InvalidOperationException(label + ": expected to contain <" + expected + "> got <" + text + ">");
            }
        }

        private static void AssertStartsWith(string expectedPrefix, string actual, string label)
        {
            if (actual == null || !actual.StartsWith(expectedPrefix, StringComparison.Ordinal))
            {
                throw new InvalidOperationException(label + ": expected to start with <" + expectedPrefix + "> got <" + actual + ">");
            }
        }

        private static void AssertEndsWith(string expectedSuffix, string actual, string label)
        {
            if (actual == null || !actual.EndsWith(expectedSuffix, StringComparison.Ordinal))
            {
                throw new InvalidOperationException(label + ": expected to end with <" + expectedSuffix + "> got <" + actual + ">");
            }
        }

        private static void AssertDoesNotContain(string text, string unexpected, string label)
        {
            if (text != null && text.Contains(unexpected))
            {
                throw new InvalidOperationException(label + ": expected not to contain <" + unexpected + "> got <" + text + ">");
            }
        }

        private static void AssertNear(float expected, float actual, string label)
        {
            if (Math.Abs(expected - actual) > 0.0005f)
            {
                throw new InvalidOperationException(label + ": expected <" + expected + "> got <" + actual + ">");
            }
        }
    }
}
