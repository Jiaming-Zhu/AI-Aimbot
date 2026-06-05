#pragma once

#include <string>

constexpr int AIM_FILTER_OFF = 0;
constexpr int AIM_FILTER_ONE_EURO = 1;
constexpr int AIM_FILTER_KALMAN = 2;

inline int NormalizeAimFilterMode(int mode) {
    return mode >= AIM_FILTER_OFF && mode <= AIM_FILTER_KALMAN
        ? mode
        : AIM_FILTER_OFF;
}

// Global Configuration
struct GlobalConfig {
    // ==================== Model Settings ====================
    // TensorRT engine selected by the desktop control panel.
    // Command-line model path still has priority over this value.
    std::string model_path = "";

    // ==================== Detection Settings ====================
    // (Ultralytics defaults)
    float conf_thres = 0.25f;  // Confidence threshold (predict default)
    float iou_thres = 0.70f;   // IoU threshold used for NMS (cfg default)
    int max_det = 300;         // maximum detections per image
    int max_nms = 30000;       // maximum boxes into NMS
    int max_wh = 7680;         // class offset constant (Ultralytics default)
    bool agnostic_nms = false; // class-aware by default

    // Capture region size (centered on screen, like Python version)
    // This actually changes what area is captured and sent to the model
    int capture_width = 640;   // Capture region width (default: 640, same as Python)
    int capture_height = 640;  // Capture region height (default: 640, same as Python)
    
    // Visualization-only: detection range box (centered on screen)
    // This does NOT change what the model sees; it's just an on-screen guide.
    bool show_detect_range = true;
    int detect_range_px = 640; // side length in pixels
    
    // ==================== Aimbot Settings ====================
    // Aimbot enable/disable
    bool aimbot_enabled = true;
    
    // Aimbot hotkey (virtual key code)
    // 0x06 = Mouse5 (Forward), 0x05 = Mouse4 (Back)
    // 0x02 = Right click, 0x01 = Left click
    int aimbot_hotkey = 0x06;  // Default: Mouse5

    // Auto-fire triggerbot. Holding this hotkey also activates target tracking.
    bool auto_fire_enabled = true;
    int auto_fire_hotkey = 0x04;  // Default: middle mouse
    
    // Whether to require foreground window for aimbot
    bool require_foreground = true;
    
    // Aim position offset (relative to detection box)
    // 0.0 = Top, 0.5 = Center, 1.0 = Bottom
    float aim_offset_y = 0.2f;  // Default: head position (20% of box height)

    // ==================== Control Output Settings ====================
    // 0 = Win32 mouse_event, 1 = MAKCU serial device
    int control_backend = 0;
    std::string makcu_port = "";
    int makcu_baud = 115200;
    int makcu_protocol = 0;              // 0 = ASCII, 1 = V2 reserved/unsupported
    int makcu_move_segments = 1;
    bool makcu_fallback_to_win32 = true;
    int makcu_reconnect_interval_ms = 1000;
    bool makcu_log_io = false;
    int makcu_test_nonce = 0;             // Incremented by desktop UI to request a backend MAKCU test move
    int makcu_test_dx = 20;
    int makcu_test_dy = 0;
    
    // ==================== PID Controller Settings ====================
    // Same defaults as Python version (works well with 640x640 capture region)
    float pid_kp = 1.75f;  // Proportional - controls response speed
    float pid_ki = 0.1f;   // Integral - eliminates steady-state error
    float pid_kd = 0.0f;   // Derivative - suppresses overshoot
    float pid_max_integral = 50.0f;   // Anti-windup: max integral value
    float pid_max_output = 100.0f;    // Max mouse movement per frame
    
    // ==================== Kalman Filter Settings ====================
    float kalman_max_lost_time = 0.25f;     // Max lost time (seconds)
    float kalman_reset_threshold = 150.0f;  // Teleport reset threshold (pixels)
    float kalman_max_speed = 2000.0f;       // Max speed limit (pixels/second)
    float kalman_process_noise = 0.05f;     // Process noise Q (sensitivity, higher = more responsive)
    float kalman_measurement_noise = 1.0f;  // Measurement noise R (smoothness, higher = smoother)

    // ==================== Control Stability Settings ====================
    bool robust_tracking_enabled = true;    // Deprecated: robust target locking is always enabled
    int aim_filter_mode = AIM_FILTER_ONE_EURO; // 0=off, 1=One Euro, 2=Kalman
    float tracker_low_conf_thres = 0.10f;   // Low-conf boxes may update existing tracks only
    float tracker_match_distance = 120.0f;  // Max aim-point distance for same-target association
    float tracker_max_lost_time = 0.25f;    // Deprecated compatibility key ignored by Aimmy-style sticky
    float tracker_active_bonus = 0.50f;     // Deprecated compatibility key ignored by Aimmy-style sticky
    float tracker_switch_margin = 0.10f;    // Deprecated compatibility key ignored by Aimmy-style sticky
    float tracker_deadzone_percent = 20.0f; // Control-output deadzone radius as % of target box width
    bool tracker_strict_lock = true;        // Deprecated compatibility key ignored by Aimmy-style sticky
    bool tracker_require_release_to_reacquire = true; // Deprecated compatibility key ignored by Aimmy-style sticky

    bool one_euro_enabled = true;           // Deprecated mirror of aim_filter_mode == 1
    float one_euro_min_cutoff = 2.0f;       // Lower = smoother, higher = more responsive
    float one_euro_beta = 0.05f;            // Speed-based responsiveness
    float one_euro_d_cutoff = 1.0f;         // Derivative smoothing

    bool bezier_enabled = true;
    float bezier_duration_ms = 25.0f;       // Deprecated compatibility key; smoothness now controls path steps
    float bezier_curve_strength = 0.25f;    // Bezier handle length relative to requested move
    float bezier_replan_threshold = 12.0f;  // Deprecated compatibility key
    bool control_loop_enabled = true;
    int aim_smoothness = 50;                // 0=pure PID, 1=one-step path, 100=slow/silky path
    bool motion_advanced_override_enabled = false; // Deprecated compatibility key; motion_* is not used by default control
    float motion_max_step_px = 6.0f;
    float motion_near_max_step_px = 2.5f;
    float motion_near_radius_px = 40.0f;
    float motion_max_speed_px_s = 1800.0f;
    float motion_max_accel_px_s2 = 24000.0f;
    int motion_steps = 12;
    float motion_replan_threshold_px = 35.0f;
    float motion_replan_blend = 0.35f;
    float lock_start_max_error_px = 0.0f;
    bool debug_control_output = false;      // Verbose target/move logging
    bool debug_timing_output = false;       // Per-stage timing logging
    
    // ==================== Visual Settings ====================
    bool show_overlay = true;
    bool show_fov = true;
    bool show_box = true;
    bool show_line = true;
    bool show_fps = true;
    bool show_tracking_info = true;  // Show tracking status info
    
    // ==================== Keybinds ====================
    // (Virtual Key Codes)
    int toggle_menu_key = 0x50;     // Deprecated compatibility key; in-game settings menu was removed
    int toggle_aimbot_key = 0;      // Disabled by default so aimbot stays enabled
    
    // ==================== Performance Settings ====================
    bool vsync_enabled = true;      // VSync
    
    // ==================== Target Selection ====================
    // Target selection mode
    // 0 = Closest to crosshair (default)
    // 1 = Highest confidence
    // 2 = Largest box area
    int target_selection_mode = 0;
    
    // Only aim at specific class (-1 = all classes)
    int target_class_filter = -1;
};

// Singleton instance
extern GlobalConfig Config;
