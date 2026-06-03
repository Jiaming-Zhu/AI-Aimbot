#pragma once

#include "Config.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <iostream>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

/**
 * Configuration Save/Load Helper
 * Uses simple INI-style format
 */
class ConfigIO {
public:
    static inline const char* DEFAULT_CONFIG_FILE = "aimbot_config.ini";
    
    /**
     * Save current config to file
     */
    static bool Save(const std::string& filename = DEFAULT_CONFIG_FILE) {
        NormalizeConfig();

        std::ofstream file(filename);
        if (!file.is_open()) {
            std::cerr << "[ConfigIO] Failed to open file for writing: " << filename << std::endl;
            return false;
        }
        
        file << "# AI Aimbot Configuration\n";
        file << "# Auto-generated - Do not edit while program is running\n\n";

        // Model
        file << "[Model]\n";
        file << "model_path=" << Config.model_path << "\n";
        file << "\n";
        
        // Detection
        file << "[Detection]\n";
        file << "conf_thres=" << Config.conf_thres << "\n";
        file << "iou_thres=" << Config.iou_thres << "\n";
        file << "agnostic_nms=" << (Config.agnostic_nms ? 1 : 0) << "\n";
        file << "capture_width=" << Config.capture_width << "\n";
        file << "capture_height=" << Config.capture_height << "\n";
        file << "\n";
        
        // Aimbot
        file << "[Aimbot]\n";
        file << "aimbot_enabled=" << (Config.aimbot_enabled ? 1 : 0) << "\n";
        file << "aimbot_hotkey=" << Config.aimbot_hotkey << "\n";
        file << "require_foreground=" << (Config.require_foreground ? 1 : 0) << "\n";
        file << "aim_offset_y=" << Config.aim_offset_y << "\n";
        file << "target_selection_mode=" << Config.target_selection_mode << "\n";
        file << "target_class_filter=" << Config.target_class_filter << "\n";
        file << "\n";

        // Control Output
        file << "[ControlOutput]\n";
        file << "control_backend=" << Config.control_backend << "\n";
        file << "makcu_port=" << Config.makcu_port << "\n";
        file << "makcu_baud=" << Config.makcu_baud << "\n";
        file << "makcu_protocol=" << Config.makcu_protocol << "\n";
        file << "makcu_move_segments=" << Config.makcu_move_segments << "\n";
        file << "makcu_fallback_to_win32=" << (Config.makcu_fallback_to_win32 ? 1 : 0) << "\n";
        file << "makcu_reconnect_interval_ms=" << Config.makcu_reconnect_interval_ms << "\n";
        file << "makcu_log_io=" << (Config.makcu_log_io ? 1 : 0) << "\n";
        file << "makcu_test_nonce=" << Config.makcu_test_nonce << "\n";
        file << "makcu_test_dx=" << Config.makcu_test_dx << "\n";
        file << "makcu_test_dy=" << Config.makcu_test_dy << "\n";
        file << "\n";
        
        // PID
        file << "[PID]\n";
        file << "pid_kp=" << Config.pid_kp << "\n";
        file << "pid_ki=" << Config.pid_ki << "\n";
        file << "pid_kd=" << Config.pid_kd << "\n";
        file << "pid_max_integral=" << Config.pid_max_integral << "\n";
        file << "pid_max_output=" << Config.pid_max_output << "\n";
        file << "\n";
        
        // Kalman
        file << "[Kalman]\n";
        file << "kalman_max_lost_time=" << Config.kalman_max_lost_time << "\n";
        file << "kalman_reset_threshold=" << Config.kalman_reset_threshold << "\n";
        file << "kalman_max_speed=" << Config.kalman_max_speed << "\n";
        file << "kalman_process_noise=" << Config.kalman_process_noise << "\n";
        file << "kalman_measurement_noise=" << Config.kalman_measurement_noise << "\n";
        file << "\n";

        // Control Stability
        file << "[ControlStability]\n";
        file << "aim_filter_mode=" << Config.aim_filter_mode << "\n";
        file << "tracker_low_conf_thres=" << Config.tracker_low_conf_thres << "\n";
        file << "tracker_match_distance=" << Config.tracker_match_distance << "\n";
        file << "tracker_max_lost_time=" << Config.tracker_max_lost_time << "\n";
        file << "tracker_active_bonus=" << Config.tracker_active_bonus << "\n";
        file << "tracker_switch_margin=" << Config.tracker_switch_margin << "\n";
        file << "tracker_deadzone_percent=" << Config.tracker_deadzone_percent << "\n";
        file << "tracker_strict_lock=" << (Config.tracker_strict_lock ? 1 : 0) << "\n";
        file << "tracker_require_release_to_reacquire="
             << (Config.tracker_require_release_to_reacquire ? 1 : 0) << "\n";
        file << "one_euro_min_cutoff=" << Config.one_euro_min_cutoff << "\n";
        file << "one_euro_beta=" << Config.one_euro_beta << "\n";
        file << "one_euro_d_cutoff=" << Config.one_euro_d_cutoff << "\n";
        file << "bezier_enabled=" << (Config.bezier_enabled ? 1 : 0) << "\n";
        file << "bezier_duration_ms=" << Config.bezier_duration_ms << "\n";
        file << "bezier_curve_strength=" << Config.bezier_curve_strength << "\n";
        file << "bezier_replan_threshold=" << Config.bezier_replan_threshold << "\n";
        file << "control_loop_enabled=" << (Config.control_loop_enabled ? 1 : 0) << "\n";
        file << "aim_smoothness=" << Config.aim_smoothness << "\n";
        file << "motion_advanced_override_enabled="
             << (Config.motion_advanced_override_enabled ? 1 : 0) << "\n";
        file << "motion_max_step_px=" << Config.motion_max_step_px << "\n";
        file << "motion_near_max_step_px=" << Config.motion_near_max_step_px << "\n";
        file << "motion_near_radius_px=" << Config.motion_near_radius_px << "\n";
        file << "motion_max_speed_px_s=" << Config.motion_max_speed_px_s << "\n";
        file << "motion_max_accel_px_s2=" << Config.motion_max_accel_px_s2 << "\n";
        file << "motion_steps=" << Config.motion_steps << "\n";
        file << "motion_replan_threshold_px=" << Config.motion_replan_threshold_px << "\n";
        file << "motion_replan_blend=" << Config.motion_replan_blend << "\n";
        file << "lock_start_max_error_px=" << Config.lock_start_max_error_px << "\n";
        file << "debug_control_output=" << (Config.debug_control_output ? 1 : 0) << "\n";
        file << "debug_timing_output=" << (Config.debug_timing_output ? 1 : 0) << "\n";
        file << "\n";
        
        // Visual
        file << "[Visual]\n";
        file << "show_overlay=" << (Config.show_overlay ? 1 : 0) << "\n";
        file << "show_fov=" << (Config.show_fov ? 1 : 0) << "\n";
        file << "show_box=" << (Config.show_box ? 1 : 0) << "\n";
        file << "show_line=" << (Config.show_line ? 1 : 0) << "\n";
        file << "show_fps=" << (Config.show_fps ? 1 : 0) << "\n";
        file << "show_tracking_info=" << (Config.show_tracking_info ? 1 : 0) << "\n";
        file << "show_detect_range=" << (Config.show_detect_range ? 1 : 0) << "\n";
        file << "detect_range_px=" << Config.detect_range_px << "\n";
        file << "vsync_enabled=" << (Config.vsync_enabled ? 1 : 0) << "\n";
        file << "\n";
        
        // Keybinds
        file << "[Keybinds]\n";
        file << "toggle_menu_key=" << Config.toggle_menu_key << "\n";
        file << "toggle_aimbot_key=" << Config.toggle_aimbot_key << "\n";
        
        file.close();
        std::cout << "[ConfigIO] Config saved to: " << filename << std::endl;
        return true;
    }
    
    /**
     * Load config from file
     */
    static bool Load(const std::string& filename = DEFAULT_CONFIG_FILE) {
        std::ifstream file(filename);
        if (!file.is_open()) {
            std::cout << "[ConfigIO] Config file not found: " << filename << " (using defaults)" << std::endl;
            return false;
        }
        
        std::string line;
        bool aimFilterModeLoaded = false;
        bool legacyOneEuroLoaded = false;
        bool legacyOneEuroEnabled = Config.one_euro_enabled;
        while (std::getline(file, line)) {
            // Skip comments and empty lines
            if (line.empty() || line[0] == '#' || line[0] == '[') continue;
            
            // Parse key=value
            size_t pos = line.find('=');
            if (pos == std::string::npos) continue;
            
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            
            // Trim whitespace
            while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
            while (!value.empty() && (value[0] == ' ' || value[0] == '\t')) value.erase(0, 1);
            
            // Apply value
            try {
                // Model
                if (key == "model_path") Config.model_path = value;

                // Detection
                else if (key == "conf_thres") Config.conf_thres = std::stof(value);
                else if (key == "iou_thres") Config.iou_thres = std::stof(value);
                else if (key == "agnostic_nms") Config.agnostic_nms = (std::stoi(value) != 0);
                else if (key == "capture_width") Config.capture_width = std::stoi(value);
                else if (key == "capture_height") Config.capture_height = std::stoi(value);
                
                // Aimbot
                else if (key == "aimbot_enabled") Config.aimbot_enabled = (std::stoi(value) != 0);
                else if (key == "aimbot_hotkey") Config.aimbot_hotkey = std::stoi(value);
                else if (key == "require_foreground") Config.require_foreground = (std::stoi(value) != 0);
                else if (key == "aim_offset_y") Config.aim_offset_y = std::stof(value);
                else if (key == "target_selection_mode") Config.target_selection_mode = std::stoi(value);
                else if (key == "target_class_filter") Config.target_class_filter = std::stoi(value);

                // Control Output
                else if (key == "control_backend") Config.control_backend = std::stoi(value);
                else if (key == "makcu_port") Config.makcu_port = value;
                else if (key == "makcu_baud") Config.makcu_baud = std::stoi(value);
                else if (key == "makcu_protocol") Config.makcu_protocol = std::stoi(value);
                else if (key == "makcu_move_segments") Config.makcu_move_segments = std::stoi(value);
                else if (key == "makcu_fallback_to_win32") Config.makcu_fallback_to_win32 = (std::stoi(value) != 0);
                else if (key == "makcu_reconnect_interval_ms") Config.makcu_reconnect_interval_ms = std::stoi(value);
                else if (key == "makcu_log_io") Config.makcu_log_io = (std::stoi(value) != 0);
                else if (key == "makcu_test_nonce") Config.makcu_test_nonce = std::stoi(value);
                else if (key == "makcu_test_dx") Config.makcu_test_dx = std::stoi(value);
                else if (key == "makcu_test_dy") Config.makcu_test_dy = std::stoi(value);
                
                // PID
                else if (key == "pid_kp") Config.pid_kp = std::stof(value);
                else if (key == "pid_ki") Config.pid_ki = std::stof(value);
                else if (key == "pid_kd") Config.pid_kd = std::stof(value);
                else if (key == "pid_max_integral") Config.pid_max_integral = std::stof(value);
                else if (key == "pid_max_output") Config.pid_max_output = std::stof(value);
                
                // Kalman
                else if (key == "kalman_max_lost_time") Config.kalman_max_lost_time = std::stof(value);
                else if (key == "kalman_reset_threshold") Config.kalman_reset_threshold = std::stof(value);
                else if (key == "kalman_max_speed") Config.kalman_max_speed = std::stof(value);
                else if (key == "kalman_process_noise") Config.kalman_process_noise = std::stof(value);
                else if (key == "kalman_measurement_noise") Config.kalman_measurement_noise = std::stof(value);

                // Control Stability
                else if (key == "robust_tracking_enabled") Config.robust_tracking_enabled = (std::stoi(value) != 0);
                else if (key == "aim_filter_mode") {
                    Config.aim_filter_mode = std::stoi(value);
                    aimFilterModeLoaded = true;
                }
                else if (key == "tracker_low_conf_thres") Config.tracker_low_conf_thres = std::stof(value);
                else if (key == "tracker_match_distance") Config.tracker_match_distance = std::stof(value);
                else if (key == "tracker_max_lost_time") Config.tracker_max_lost_time = std::stof(value);
                else if (key == "tracker_active_bonus") Config.tracker_active_bonus = std::stof(value);
                else if (key == "tracker_switch_margin") Config.tracker_switch_margin = std::stof(value);
                else if (key == "tracker_deadzone_percent") Config.tracker_deadzone_percent = std::stof(value);
                else if (key == "tracker_strict_lock") Config.tracker_strict_lock = (std::stoi(value) != 0);
                else if (key == "tracker_require_release_to_reacquire")
                    Config.tracker_require_release_to_reacquire = (std::stoi(value) != 0);
                else if (key == "one_euro_enabled") {
                    legacyOneEuroEnabled = (std::stoi(value) != 0);
                    legacyOneEuroLoaded = true;
                }
                else if (key == "one_euro_min_cutoff") Config.one_euro_min_cutoff = std::stof(value);
                else if (key == "one_euro_beta") Config.one_euro_beta = std::stof(value);
                else if (key == "one_euro_d_cutoff") Config.one_euro_d_cutoff = std::stof(value);
                else if (key == "bezier_enabled") Config.bezier_enabled = (std::stoi(value) != 0);
                else if (key == "bezier_duration_ms") Config.bezier_duration_ms = std::stof(value);
                else if (key == "bezier_curve_strength") Config.bezier_curve_strength = std::stof(value);
                else if (key == "bezier_replan_threshold") Config.bezier_replan_threshold = std::stof(value);
                else if (key == "control_loop_enabled") Config.control_loop_enabled = (std::stoi(value) != 0);
                else if (key == "aim_smoothness") Config.aim_smoothness = std::stoi(value);
                else if (key == "motion_advanced_override_enabled") {
                    Config.motion_advanced_override_enabled = (std::stoi(value) != 0);
                }
                else if (key == "motion_max_step_px") Config.motion_max_step_px = std::stof(value);
                else if (key == "motion_near_max_step_px") Config.motion_near_max_step_px = std::stof(value);
                else if (key == "motion_near_radius_px") Config.motion_near_radius_px = std::stof(value);
                else if (key == "motion_max_speed_px_s") Config.motion_max_speed_px_s = std::stof(value);
                else if (key == "motion_max_accel_px_s2") Config.motion_max_accel_px_s2 = std::stof(value);
                else if (key == "motion_steps") Config.motion_steps = std::stoi(value);
                else if (key == "motion_replan_threshold_px") Config.motion_replan_threshold_px = std::stof(value);
                else if (key == "motion_replan_blend") Config.motion_replan_blend = std::stof(value);
                else if (key == "lock_start_max_error_px") Config.lock_start_max_error_px = std::stof(value);
                else if (key == "debug_control_output") Config.debug_control_output = (std::stoi(value) != 0);
                else if (key == "debug_timing_output") Config.debug_timing_output = (std::stoi(value) != 0);
                
                // Visual
                else if (key == "show_overlay") Config.show_overlay = (std::stoi(value) != 0);
                else if (key == "show_fov") Config.show_fov = (std::stoi(value) != 0);
                else if (key == "show_box") Config.show_box = (std::stoi(value) != 0);
                else if (key == "show_line") Config.show_line = (std::stoi(value) != 0);
                else if (key == "show_fps") Config.show_fps = (std::stoi(value) != 0);
                else if (key == "show_tracking_info") Config.show_tracking_info = (std::stoi(value) != 0);
                else if (key == "show_detect_range") Config.show_detect_range = (std::stoi(value) != 0);
                else if (key == "detect_range_px") Config.detect_range_px = std::stoi(value);
                else if (key == "vsync_enabled") Config.vsync_enabled = (std::stoi(value) != 0);
                
                // Keybinds
                else if (key == "toggle_menu_key") Config.toggle_menu_key = std::stoi(value);
                else if (key == "toggle_aimbot_key") Config.toggle_aimbot_key = std::stoi(value);
                
            } catch (const std::exception& e) {
                std::cerr << "[ConfigIO] Error parsing " << key << ": " << e.what() << std::endl;
            }
        }
        
        file.close();
        if (!aimFilterModeLoaded && legacyOneEuroLoaded) {
            Config.aim_filter_mode = legacyOneEuroEnabled ? AIM_FILTER_ONE_EURO : AIM_FILTER_OFF;
        }
        NormalizeConfig();
        std::cout << "[ConfigIO] Config loaded from: " << filename << std::endl;
        return true;
    }

private:
    static void NormalizeConfig() {
        if (Config.makcu_protocol != 0) {
            Config.makcu_protocol = 0;
        }
        Config.aim_filter_mode = NormalizeAimFilterMode(Config.aim_filter_mode);
        Config.robust_tracking_enabled = true;
        Config.one_euro_enabled = (Config.aim_filter_mode == AIM_FILTER_ONE_EURO);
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
    }
};
