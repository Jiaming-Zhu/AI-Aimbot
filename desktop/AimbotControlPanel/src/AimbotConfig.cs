using System;
using System.Globalization;
using System.IO;

namespace AimbotControlPanel
{
    public sealed class AimbotConfig
    {
        public string ModelPath { get; set; }

        public float ConfThreshold { get; set; }
        public float IouThreshold { get; set; }
        public bool AgnosticNms { get; set; }
        public int CaptureWidth { get; set; }
        public int CaptureHeight { get; set; }

        public bool AimbotEnabled { get; set; }
        public int AimbotHotkey { get; set; }
        public bool RequireForeground { get; set; }
        public float AimOffsetY { get; set; }
        public int TargetSelectionMode { get; set; }
        public int TargetClassFilter { get; set; }

        public int ControlBackend { get; set; }
        public string MakcuPort { get; set; }
        public int MakcuBaud { get; set; }
        public int MakcuProtocol { get; set; }
        public int MakcuMoveSegments { get; set; }
        public bool MakcuFallbackToWin32 { get; set; }
        public int MakcuReconnectIntervalMs { get; set; }
        public bool MakcuLogIo { get; set; }
        public int MakcuTestNonce { get; set; }
        public int MakcuTestDx { get; set; }
        public int MakcuTestDy { get; set; }

        public float PidKp { get; set; }
        public float PidKi { get; set; }
        public float PidKd { get; set; }
        public float PidMaxIntegral { get; set; }
        public float PidMaxOutput { get; set; }

        public float KalmanMaxLostTime { get; set; }
        public float KalmanResetThreshold { get; set; }
        public float KalmanMaxSpeed { get; set; }
        public float KalmanProcessNoise { get; set; }
        public float KalmanMeasurementNoise { get; set; }

        public bool RobustTrackingEnabled { get; set; }
        public int AimFilterMode { get; set; }
        public float TrackerLowConfThreshold { get; set; }
        public float TrackerMatchDistance { get; set; }
        public float TrackerMaxLostTime { get; set; }
        public float TrackerActiveBonus { get; set; }
        public float TrackerSwitchMargin { get; set; }
        public float TrackerDeadzonePercent { get; set; }
        public bool TrackerStrictLock { get; set; }
        public bool TrackerRequireReleaseToReacquire { get; set; }

        public bool OneEuroEnabled { get; set; }
        public float OneEuroMinCutoff { get; set; }
        public float OneEuroBeta { get; set; }
        public float OneEuroDCutoff { get; set; }

        public bool BezierEnabled { get; set; }
        public float BezierDurationMs { get; set; }
        public float BezierCurveStrength { get; set; }
        public float BezierReplanThreshold { get; set; }
        public bool ControlLoopEnabled { get; set; }
        public int AimSmoothness { get; set; }
        public bool MotionAdvancedOverrideEnabled { get; set; }
        public float MotionMaxStepPx { get; set; }
        public float MotionNearMaxStepPx { get; set; }
        public float MotionNearRadiusPx { get; set; }
        public float MotionMaxSpeedPxS { get; set; }
        public float MotionMaxAccelPxS2 { get; set; }
        public int MotionSteps { get; set; }
        public float MotionReplanThresholdPx { get; set; }
        public float MotionReplanBlend { get; set; }
        public float LockStartMaxErrorPx { get; set; }
        public bool DebugControlOutput { get; set; }
        public bool DebugTimingOutput { get; set; }

        public bool ShowOverlay { get; set; }
        public bool ShowFov { get; set; }
        public bool ShowBox { get; set; }
        public bool ShowLine { get; set; }
        public bool ShowFps { get; set; }
        public bool ShowTrackingInfo { get; set; }
        public bool ShowDetectionRange { get; set; }
        public int DetectionRangePx { get; set; }
        public bool VsyncEnabled { get; set; }

        public int ToggleMenuKey { get; set; }
        public int ToggleAimbotKey { get; set; }

        public static AimbotConfig CreateDefault()
        {
            return new AimbotConfig
            {
                ModelPath = "",
                ConfThreshold = 0.25f,
                IouThreshold = 0.70f,
                AgnosticNms = false,
                CaptureWidth = 640,
                CaptureHeight = 640,
                AimbotEnabled = true,
                AimbotHotkey = 0x06,
                RequireForeground = true,
                AimOffsetY = 0.2f,
                TargetSelectionMode = 0,
                TargetClassFilter = -1,
                ControlBackend = 0,
                MakcuPort = "",
                MakcuBaud = 115200,
                MakcuProtocol = 0,
                MakcuMoveSegments = 1,
                MakcuFallbackToWin32 = true,
                MakcuReconnectIntervalMs = 1000,
                MakcuLogIo = false,
                MakcuTestNonce = 0,
                MakcuTestDx = 20,
                MakcuTestDy = 0,
                PidKp = 1.75f,
                PidKi = 0.1f,
                PidKd = 0.0f,
                PidMaxIntegral = 50.0f,
                PidMaxOutput = 100.0f,
                KalmanMaxLostTime = 0.25f,
                KalmanResetThreshold = 150.0f,
                KalmanMaxSpeed = 2000.0f,
                KalmanProcessNoise = 0.05f,
                KalmanMeasurementNoise = 1.0f,
                RobustTrackingEnabled = true,
                AimFilterMode = 1,
                TrackerLowConfThreshold = 0.10f,
                TrackerMatchDistance = 120.0f,
                TrackerMaxLostTime = 0.25f,
                TrackerActiveBonus = 0.50f,
                TrackerSwitchMargin = 0.10f,
                TrackerDeadzonePercent = 20.0f,
                TrackerStrictLock = true,
                TrackerRequireReleaseToReacquire = true,
                OneEuroEnabled = true,
                OneEuroMinCutoff = 2.0f,
                OneEuroBeta = 0.05f,
                OneEuroDCutoff = 1.0f,
                BezierEnabled = true,
                BezierDurationMs = 25.0f,
                BezierCurveStrength = 0.25f,
                BezierReplanThreshold = 12.0f,
                ControlLoopEnabled = true,
                AimSmoothness = 50,
                MotionAdvancedOverrideEnabled = false,
                MotionMaxStepPx = 6.0f,
                MotionNearMaxStepPx = 2.5f,
                MotionNearRadiusPx = 40.0f,
                MotionMaxSpeedPxS = 1800.0f,
                MotionMaxAccelPxS2 = 24000.0f,
                MotionSteps = 12,
                MotionReplanThresholdPx = 35.0f,
                MotionReplanBlend = 0.35f,
                LockStartMaxErrorPx = 0.0f,
                DebugControlOutput = false,
                DebugTimingOutput = false,
                ShowOverlay = true,
                ShowFov = true,
                ShowBox = true,
                ShowLine = true,
                ShowFps = true,
                ShowTrackingInfo = true,
                ShowDetectionRange = true,
                DetectionRangePx = 640,
                VsyncEnabled = true,
                ToggleMenuKey = 0x50,
                ToggleAimbotKey = 0x4F
            };
        }

        public void RequestMakcuBackendTestMove(int dx, int dy)
        {
            ControlBackend = 1;
            MakcuTestNonce++;
            if (MakcuTestNonce <= 0)
            {
                MakcuTestNonce = 1;
            }
            MakcuTestDx = dx;
            MakcuTestDy = dy;
        }
    }

    public static class ConfigStore
    {
        private static readonly CultureInfo Inv = CultureInfo.InvariantCulture;

        public static AimbotConfig Load(string path)
        {
            var config = AimbotConfig.CreateDefault();
            if (string.IsNullOrEmpty(path) || !File.Exists(path))
            {
                return config;
            }

            var ini = IniDocument.Load(path);
            config.ModelPath = ini.GetString("Model", "model_path", config.ModelPath);

            config.ConfThreshold = ini.GetFloat("Detection", "conf_thres", config.ConfThreshold);
            config.IouThreshold = ini.GetFloat("Detection", "iou_thres", config.IouThreshold);
            config.AgnosticNms = ini.GetBool("Detection", "agnostic_nms", config.AgnosticNms);
            config.CaptureWidth = ini.GetInt("Detection", "capture_width", config.CaptureWidth);
            config.CaptureHeight = ini.GetInt("Detection", "capture_height", config.CaptureHeight);

            config.AimbotEnabled = ini.GetBool("Aimbot", "aimbot_enabled", config.AimbotEnabled);
            config.AimbotHotkey = ini.GetInt("Aimbot", "aimbot_hotkey", config.AimbotHotkey);
            config.RequireForeground = ini.GetBool("Aimbot", "require_foreground", config.RequireForeground);
            config.AimOffsetY = ini.GetFloat("Aimbot", "aim_offset_y", config.AimOffsetY);
            config.TargetSelectionMode = ini.GetInt("Aimbot", "target_selection_mode", config.TargetSelectionMode);
            config.TargetClassFilter = ini.GetInt("Aimbot", "target_class_filter", config.TargetClassFilter);

            config.ControlBackend = ini.GetInt("ControlOutput", "control_backend", config.ControlBackend);
            config.MakcuPort = ini.GetString("ControlOutput", "makcu_port", config.MakcuPort);
            config.MakcuBaud = ini.GetInt("ControlOutput", "makcu_baud", config.MakcuBaud);
            config.MakcuProtocol = ini.GetInt("ControlOutput", "makcu_protocol", config.MakcuProtocol);
            config.MakcuProtocol = NormalizeMakcuProtocol(config.MakcuProtocol);
            config.MakcuMoveSegments = ini.GetInt("ControlOutput", "makcu_move_segments", config.MakcuMoveSegments);
            config.MakcuFallbackToWin32 = ini.GetBool("ControlOutput", "makcu_fallback_to_win32", config.MakcuFallbackToWin32);
            config.MakcuReconnectIntervalMs = ini.GetInt("ControlOutput", "makcu_reconnect_interval_ms", config.MakcuReconnectIntervalMs);
            config.MakcuLogIo = ini.GetBool("ControlOutput", "makcu_log_io", config.MakcuLogIo);
            config.MakcuTestNonce = ini.GetInt("ControlOutput", "makcu_test_nonce", config.MakcuTestNonce);
            config.MakcuTestDx = ini.GetInt("ControlOutput", "makcu_test_dx", config.MakcuTestDx);
            config.MakcuTestDy = ini.GetInt("ControlOutput", "makcu_test_dy", config.MakcuTestDy);

            config.PidKp = ini.GetFloat("PID", "pid_kp", config.PidKp);
            config.PidKi = ini.GetFloat("PID", "pid_ki", config.PidKi);
            config.PidKd = ini.GetFloat("PID", "pid_kd", config.PidKd);
            config.PidMaxIntegral = ini.GetFloat("PID", "pid_max_integral", config.PidMaxIntegral);
            config.PidMaxOutput = ini.GetFloat("PID", "pid_max_output", config.PidMaxOutput);

            config.KalmanMaxLostTime = ini.GetFloat("Kalman", "kalman_max_lost_time", config.KalmanMaxLostTime);
            config.KalmanResetThreshold = ini.GetFloat("Kalman", "kalman_reset_threshold", config.KalmanResetThreshold);
            config.KalmanMaxSpeed = ini.GetFloat("Kalman", "kalman_max_speed", config.KalmanMaxSpeed);
            config.KalmanProcessNoise = ini.GetFloat("Kalman", "kalman_process_noise", config.KalmanProcessNoise);
            config.KalmanMeasurementNoise = ini.GetFloat("Kalman", "kalman_measurement_noise", config.KalmanMeasurementNoise);

            config.RobustTrackingEnabled = true;
            var explicitAimFilterMode = ini.GetString("ControlStability", "aim_filter_mode", null);
            if (explicitAimFilterMode != null)
            {
                config.AimFilterMode = NormalizeAimFilterMode(ini.GetInt("ControlStability", "aim_filter_mode", config.AimFilterMode));
            }
            else
            {
                config.AimFilterMode = ini.GetBool("ControlStability", "one_euro_enabled", config.OneEuroEnabled) ? 1 : 0;
            }
            config.OneEuroEnabled = config.AimFilterMode == 1;
            config.TrackerLowConfThreshold = ini.GetFloat("ControlStability", "tracker_low_conf_thres", config.TrackerLowConfThreshold);
            config.TrackerMatchDistance = ini.GetFloat("ControlStability", "tracker_match_distance", config.TrackerMatchDistance);
            config.TrackerMaxLostTime = ini.GetFloat("ControlStability", "tracker_max_lost_time", config.TrackerMaxLostTime);
            config.TrackerActiveBonus = ini.GetFloat("ControlStability", "tracker_active_bonus", config.TrackerActiveBonus);
            config.TrackerSwitchMargin = ini.GetFloat("ControlStability", "tracker_switch_margin", config.TrackerSwitchMargin);
            config.TrackerDeadzonePercent = ini.GetFloat("ControlStability", "tracker_deadzone_percent", config.TrackerDeadzonePercent);
            config.TrackerStrictLock = ini.GetBool("ControlStability", "tracker_strict_lock", config.TrackerStrictLock);
            config.TrackerRequireReleaseToReacquire = ini.GetBool("ControlStability", "tracker_require_release_to_reacquire", config.TrackerRequireReleaseToReacquire);
            config.OneEuroMinCutoff = ini.GetFloat("ControlStability", "one_euro_min_cutoff", config.OneEuroMinCutoff);
            config.OneEuroBeta = ini.GetFloat("ControlStability", "one_euro_beta", config.OneEuroBeta);
            config.OneEuroDCutoff = ini.GetFloat("ControlStability", "one_euro_d_cutoff", config.OneEuroDCutoff);
            config.BezierEnabled = ini.GetBool("ControlStability", "bezier_enabled", config.BezierEnabled);
            config.BezierDurationMs = ini.GetFloat("ControlStability", "bezier_duration_ms", config.BezierDurationMs);
            config.BezierCurveStrength = ini.GetFloat("ControlStability", "bezier_curve_strength", config.BezierCurveStrength);
            config.BezierReplanThreshold = ini.GetFloat("ControlStability", "bezier_replan_threshold", config.BezierReplanThreshold);
            config.ControlLoopEnabled = ini.GetBool("ControlStability", "control_loop_enabled", config.ControlLoopEnabled);
            config.AimSmoothness = Clamp(ini.GetInt("ControlStability", "aim_smoothness", config.AimSmoothness), 1, 100);
            config.MotionAdvancedOverrideEnabled = ini.GetBool("ControlStability", "motion_advanced_override_enabled", config.MotionAdvancedOverrideEnabled);
            config.MotionMaxStepPx = Math.Max(0.0f, ini.GetFloat("ControlStability", "motion_max_step_px", config.MotionMaxStepPx));
            config.MotionNearMaxStepPx = Math.Max(0.0f, ini.GetFloat("ControlStability", "motion_near_max_step_px", config.MotionNearMaxStepPx));
            config.MotionNearRadiusPx = Math.Max(1.0f, ini.GetFloat("ControlStability", "motion_near_radius_px", config.MotionNearRadiusPx));
            config.MotionMaxSpeedPxS = Math.Max(0.0f, ini.GetFloat("ControlStability", "motion_max_speed_px_s", config.MotionMaxSpeedPxS));
            config.MotionMaxAccelPxS2 = Math.Max(0.0f, ini.GetFloat("ControlStability", "motion_max_accel_px_s2", config.MotionMaxAccelPxS2));
            config.MotionSteps = Clamp(ini.GetInt("ControlStability", "motion_steps", config.MotionSteps), 1, 80);
            config.MotionReplanThresholdPx = Math.Max(0.0f, ini.GetFloat("ControlStability", "motion_replan_threshold_px", config.MotionReplanThresholdPx));
            config.MotionReplanBlend = Math.Max(0.0f, Math.Min(1.0f, ini.GetFloat("ControlStability", "motion_replan_blend", config.MotionReplanBlend)));
            config.LockStartMaxErrorPx = Math.Max(0.0f, ini.GetFloat("ControlStability", "lock_start_max_error_px", config.LockStartMaxErrorPx));
            config.DebugControlOutput = ini.GetBool("ControlStability", "debug_control_output", config.DebugControlOutput);
            config.DebugTimingOutput = ini.GetBool("ControlStability", "debug_timing_output", config.DebugTimingOutput);

            config.ShowOverlay = ini.GetBool("Visual", "show_overlay", config.ShowOverlay);
            config.ShowFov = ini.GetBool("Visual", "show_fov", config.ShowFov);
            config.ShowBox = ini.GetBool("Visual", "show_box", config.ShowBox);
            config.ShowLine = ini.GetBool("Visual", "show_line", config.ShowLine);
            config.ShowFps = ini.GetBool("Visual", "show_fps", config.ShowFps);
            config.ShowTrackingInfo = ini.GetBool("Visual", "show_tracking_info", config.ShowTrackingInfo);
            config.ShowDetectionRange = ini.GetBool("Visual", "show_detect_range", config.ShowDetectionRange);
            config.DetectionRangePx = ini.GetInt("Visual", "detect_range_px", config.DetectionRangePx);
            config.VsyncEnabled = ini.GetBool("Visual", "vsync_enabled", config.VsyncEnabled);

            config.ToggleMenuKey = ini.GetInt("Keybinds", "toggle_menu_key", config.ToggleMenuKey);
            config.ToggleAimbotKey = ini.GetInt("Keybinds", "toggle_aimbot_key", config.ToggleAimbotKey);

            return config;
        }

        public static void Save(string path, AimbotConfig config)
        {
            var ini = new IniDocument();

            ini.Set("Model", "model_path", config.ModelPath ?? "");

            ini.Set("Detection", "conf_thres", F(config.ConfThreshold));
            ini.Set("Detection", "iou_thres", F(config.IouThreshold));
            ini.Set("Detection", "agnostic_nms", B(config.AgnosticNms));
            ini.Set("Detection", "capture_width", config.CaptureWidth.ToString(Inv));
            ini.Set("Detection", "capture_height", config.CaptureHeight.ToString(Inv));

            ini.Set("Aimbot", "aimbot_enabled", B(config.AimbotEnabled));
            ini.Set("Aimbot", "aimbot_hotkey", config.AimbotHotkey.ToString(Inv));
            ini.Set("Aimbot", "require_foreground", B(config.RequireForeground));
            ini.Set("Aimbot", "aim_offset_y", F(config.AimOffsetY));
            ini.Set("Aimbot", "target_selection_mode", config.TargetSelectionMode.ToString(Inv));
            ini.Set("Aimbot", "target_class_filter", config.TargetClassFilter.ToString(Inv));

            ini.Set("ControlOutput", "control_backend", config.ControlBackend.ToString(Inv));
            ini.Set("ControlOutput", "makcu_port", config.MakcuPort ?? "");
            ini.Set("ControlOutput", "makcu_baud", config.MakcuBaud.ToString(Inv));
            ini.Set("ControlOutput", "makcu_protocol", NormalizeMakcuProtocol(config.MakcuProtocol).ToString(Inv));
            ini.Set("ControlOutput", "makcu_move_segments", config.MakcuMoveSegments.ToString(Inv));
            ini.Set("ControlOutput", "makcu_fallback_to_win32", B(config.MakcuFallbackToWin32));
            ini.Set("ControlOutput", "makcu_reconnect_interval_ms", config.MakcuReconnectIntervalMs.ToString(Inv));
            ini.Set("ControlOutput", "makcu_log_io", B(config.MakcuLogIo));
            ini.Set("ControlOutput", "makcu_test_nonce", config.MakcuTestNonce.ToString(Inv));
            ini.Set("ControlOutput", "makcu_test_dx", config.MakcuTestDx.ToString(Inv));
            ini.Set("ControlOutput", "makcu_test_dy", config.MakcuTestDy.ToString(Inv));

            ini.Set("PID", "pid_kp", F(config.PidKp));
            ini.Set("PID", "pid_ki", F(config.PidKi));
            ini.Set("PID", "pid_kd", F(config.PidKd));
            ini.Set("PID", "pid_max_integral", F(config.PidMaxIntegral));
            ini.Set("PID", "pid_max_output", F(config.PidMaxOutput));

            ini.Set("Kalman", "kalman_max_lost_time", F(config.KalmanMaxLostTime));
            ini.Set("Kalman", "kalman_reset_threshold", F(config.KalmanResetThreshold));
            ini.Set("Kalman", "kalman_max_speed", F(config.KalmanMaxSpeed));
            ini.Set("Kalman", "kalman_process_noise", F(config.KalmanProcessNoise));
            ini.Set("Kalman", "kalman_measurement_noise", F(config.KalmanMeasurementNoise));

            config.AimFilterMode = NormalizeAimFilterMode(config.AimFilterMode);
            config.RobustTrackingEnabled = true;
            config.OneEuroEnabled = config.AimFilterMode == 1;
            ini.Set("ControlStability", "aim_filter_mode", config.AimFilterMode.ToString(Inv));
            ini.Set("ControlStability", "tracker_low_conf_thres", F(config.TrackerLowConfThreshold));
            ini.Set("ControlStability", "tracker_match_distance", F(config.TrackerMatchDistance));
            ini.Set("ControlStability", "tracker_max_lost_time", F(config.TrackerMaxLostTime));
            ini.Set("ControlStability", "tracker_active_bonus", F(config.TrackerActiveBonus));
            ini.Set("ControlStability", "tracker_switch_margin", F(config.TrackerSwitchMargin));
            ini.Set("ControlStability", "tracker_deadzone_percent", F(config.TrackerDeadzonePercent));
            ini.Set("ControlStability", "tracker_strict_lock", B(config.TrackerStrictLock));
            ini.Set("ControlStability", "tracker_require_release_to_reacquire", B(config.TrackerRequireReleaseToReacquire));
            ini.Set("ControlStability", "one_euro_min_cutoff", F(config.OneEuroMinCutoff));
            ini.Set("ControlStability", "one_euro_beta", F(config.OneEuroBeta));
            ini.Set("ControlStability", "one_euro_d_cutoff", F(config.OneEuroDCutoff));
            ini.Set("ControlStability", "bezier_enabled", B(config.BezierEnabled));
            ini.Set("ControlStability", "bezier_duration_ms", F(config.BezierDurationMs));
            ini.Set("ControlStability", "bezier_curve_strength", F(config.BezierCurveStrength));
            ini.Set("ControlStability", "bezier_replan_threshold", F(config.BezierReplanThreshold));
            ini.Set("ControlStability", "control_loop_enabled", B(config.ControlLoopEnabled));
            ini.Set("ControlStability", "aim_smoothness", Clamp(config.AimSmoothness, 1, 100).ToString(Inv));
            ini.Set("ControlStability", "motion_advanced_override_enabled", B(config.MotionAdvancedOverrideEnabled));
            ini.Set("ControlStability", "motion_max_step_px", F(Math.Max(0.0f, config.MotionMaxStepPx)));
            ini.Set("ControlStability", "motion_near_max_step_px", F(Math.Max(0.0f, config.MotionNearMaxStepPx)));
            ini.Set("ControlStability", "motion_near_radius_px", F(Math.Max(1.0f, config.MotionNearRadiusPx)));
            ini.Set("ControlStability", "motion_max_speed_px_s", F(Math.Max(0.0f, config.MotionMaxSpeedPxS)));
            ini.Set("ControlStability", "motion_max_accel_px_s2", F(Math.Max(0.0f, config.MotionMaxAccelPxS2)));
            ini.Set("ControlStability", "motion_steps", Clamp(config.MotionSteps, 1, 80).ToString(Inv));
            ini.Set("ControlStability", "motion_replan_threshold_px", F(Math.Max(0.0f, config.MotionReplanThresholdPx)));
            ini.Set("ControlStability", "motion_replan_blend", F(Math.Max(0.0f, Math.Min(1.0f, config.MotionReplanBlend))));
            ini.Set("ControlStability", "lock_start_max_error_px", F(Math.Max(0.0f, config.LockStartMaxErrorPx)));
            ini.Set("ControlStability", "debug_control_output", B(config.DebugControlOutput));
            ini.Set("ControlStability", "debug_timing_output", B(config.DebugTimingOutput));

            ini.Set("Visual", "show_overlay", B(config.ShowOverlay));
            ini.Set("Visual", "show_fov", B(config.ShowFov));
            ini.Set("Visual", "show_box", B(config.ShowBox));
            ini.Set("Visual", "show_line", B(config.ShowLine));
            ini.Set("Visual", "show_fps", B(config.ShowFps));
            ini.Set("Visual", "show_tracking_info", B(config.ShowTrackingInfo));
            ini.Set("Visual", "show_detect_range", B(config.ShowDetectionRange));
            ini.Set("Visual", "detect_range_px", config.DetectionRangePx.ToString(Inv));
            ini.Set("Visual", "vsync_enabled", B(config.VsyncEnabled));

            ini.Set("Keybinds", "toggle_menu_key", config.ToggleMenuKey.ToString(Inv));
            ini.Set("Keybinds", "toggle_aimbot_key", config.ToggleAimbotKey.ToString(Inv));

            var dir = Path.GetDirectoryName(path);
            if (!string.IsNullOrEmpty(dir))
            {
                Directory.CreateDirectory(dir);
            }
            var tempPath = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            ini.Save(tempPath, "# AI Aimbot Configuration\r\n# Written by Aimbot Control Panel\r\n");

            if (File.Exists(path))
            {
                File.Replace(tempPath, path, null);
            }
            else
            {
                File.Move(tempPath, path);
            }
        }

        private static string F(float value)
        {
            return value.ToString("0.######", Inv);
        }

        private static string B(bool value)
        {
            return value ? "1" : "0";
        }

        private static int NormalizeMakcuProtocol(int value)
        {
            return 0;
        }

        public static int NormalizeAimFilterMode(int value)
        {
            return value >= 0 && value <= 2 ? value : 0;
        }

        private static int Clamp(int value, int min, int max)
        {
            return Math.Max(min, Math.Min(max, value));
        }
    }
}
