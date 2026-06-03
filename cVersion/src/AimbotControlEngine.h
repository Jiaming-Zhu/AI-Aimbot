#pragma once

#include "Config.h"
#include "ControlDeadzone.h"
#include "ControlTypes.h"
#include "MotionLimiter.h"
#include "MotionStepper.h"
#include "MotionTuning.h"
#include "PIDController.h"

#include <algorithm>
#include <cmath>

struct AimbotControlEngineConfig {
    float pidKp = 1.75f;
    float pidKi = 0.1f;
    float pidKd = 0.0f;
    float pidMaxIntegral = 50.0f;
    float pidMaxOutput = 100.0f;
    float deadzoneRadiusPx = 0.0f;
    bool bezierEnabled = true;
    float bezierCurveStrength = 0.25f;
    int aimSmoothness = 50;
    float motionMaxStepPx = 0.0f;
    float motionNearMaxStepPx = 0.0f;
    float motionNearRadiusPx = 40.0f;
    float motionMaxSpeedPxS = 0.0f;
    float motionMaxAccelPxS2 = 0.0f;
    int motionSteps = 0;
    float motionReplanThresholdPx = 35.0f;
    float motionReplanBlend = 0.35f;
    float lockStartMaxErrorPx = 0.0f;
};

class AimbotControlEngine {
public:
    AimbotControlOutput update(const ControlTargetSnapshot& snapshot,
                               const AimbotControlEngineConfig& config,
                               float dtSeconds) {
        if (dtSeconds <= 0.0f) {
            dtSeconds = 0.001f;
        }
        if (dtSeconds > 0.1f) {
            dtSeconds = 0.1f;
        }

        AimbotControlOutput output;
        output.trackId = snapshot.trackId;
        if (!snapshot.valid || !snapshot.aimingActive || !snapshot.hotkeyPressed || !snapshot.windowOk) {
            reset();
            return output;
        }

        if (snapshot.trackId != m_lastTrackId) {
            reset();
            m_lastTrackId = snapshot.trackId;
        }

        const float errorX = snapshot.targetX - snapshot.centerX;
        const float errorY = snapshot.targetY - snapshot.centerY;
        output.computed = true;
        output.errorX = errorX;
        output.errorY = errorY;

        const float deadzoneRadius = snapshot.deadzoneRadiusPx > 0.0f
            ? snapshot.deadzoneRadiusPx
            : std::max(0.0f, config.deadzoneRadiusPx);
        output.deadzoneRadiusPx = deadzoneRadius;
        output.insideDeadzone = isInsideControlDeadzone(errorX, errorY, deadzoneRadius);
        if (output.insideDeadzone ||
            (config.lockStartMaxErrorPx > 0.0f &&
             MotionLength({errorX, errorY}) > config.lockStartMaxErrorPx)) {
            resetMotionOnly();
            return output;
        }

        m_pidX.setParams(config.pidKp, config.pidKi, config.pidKd,
                         config.pidMaxIntegral, config.pidMaxOutput);
        m_pidY.setParams(config.pidKp, config.pidKi, config.pidKd,
                         config.pidMaxIntegral, config.pidMaxOutput);

        MotionVec2 desired{m_pidX.compute(errorX), m_pidY.compute(errorY)};
        output.pidDx = desired.x;
        output.pidDy = desired.y;

        MotionTuning tuning = MotionTuningFromSmoothness(config.aimSmoothness);
        tuning.limiter.maxStepPx = config.motionMaxStepPx > 0.0f
            ? config.motionMaxStepPx
            : tuning.limiter.maxStepPx;
        tuning.limiter.nearMaxStepPx = config.motionNearMaxStepPx > 0.0f
            ? config.motionNearMaxStepPx
            : tuning.limiter.nearMaxStepPx;
        tuning.limiter.nearRadiusPx = config.motionNearRadiusPx > 0.0f
            ? config.motionNearRadiusPx
            : tuning.limiter.nearRadiusPx;
        if (config.motionMaxSpeedPxS > 0.0f) {
            tuning.limiter.maxSpeedPxS = config.motionMaxSpeedPxS;
        }
        if (config.motionMaxAccelPxS2 > 0.0f) {
            tuning.limiter.maxAccelPxS2 = config.motionMaxAccelPxS2;
        }
        if (config.motionSteps > 0) {
            tuning.motionSteps = std::max(1, std::min(config.motionSteps, 80));
        }
        tuning.replanThresholdPx = std::max(0.0f, config.motionReplanThresholdPx);
        tuning.replanBlend = std::max(0.0f, std::min(config.motionReplanBlend, 1.0f));

        MotionStepperConfig stepperConfig;
        stepperConfig.steps = tuning.motionSteps;
        stepperConfig.bezierEnabled = config.bezierEnabled;
        stepperConfig.curveStrength = std::max(0.0f, config.bezierCurveStrength);
        stepperConfig.replanThresholdPx = tuning.replanThresholdPx;
        stepperConfig.replanBlend = tuning.replanBlend;
        m_stepper.replan(desired, stepperConfig);

        MotionVec2 stepped = m_stepper.next();

        MotionVec2 limited = m_limiter.limit(stepped, tuning.limiter, dtSeconds);
        output.dx = limited.x;
        output.dy = limited.y;
        output.limitedDx = limited.x;
        output.limitedDy = limited.y;

        output.residualBeforeX = m_residualX;
        output.residualBeforeY = m_residualY;
        m_residualX += limited.x;
        m_residualY += limited.y;

        output.quantizedX = static_cast<int>(std::round(m_residualX));
        output.quantizedY = static_cast<int>(std::round(m_residualY));
        m_residualX -= static_cast<float>(output.quantizedX);
        m_residualY -= static_cast<float>(output.quantizedY);
        output.residualAfterX = m_residualX;
        output.residualAfterY = m_residualY;
        output.shouldOutput = output.quantizedX != 0 || output.quantizedY != 0;
        return output;
    }

    void reset() {
        m_pidX.reset();
        m_pidY.reset();
        resetMotionOnly();
        m_lastTrackId = -1;
    }

private:
    void resetMotionOnly() {
        m_stepper.reset();
        m_limiter.reset();
        m_residualX = 0.0f;
        m_residualY = 0.0f;
    }

    PIDController m_pidX;
    PIDController m_pidY;
    MotionStepper m_stepper;
    MotionLimiter m_limiter;
    float m_residualX = 0.0f;
    float m_residualY = 0.0f;
    int m_lastTrackId = -1;
};

inline AimbotControlEngineConfig AimbotControlEngineConfigFromGlobal(const GlobalConfig& config) {
    AimbotControlEngineConfig out;
    out.pidKp = config.pid_kp;
    out.pidKi = config.pid_ki;
    out.pidKd = config.pid_kd;
    out.pidMaxIntegral = config.pid_max_integral;
    out.pidMaxOutput = config.pid_max_output;
    out.bezierEnabled = config.bezier_enabled;
    out.bezierCurveStrength = config.bezier_curve_strength;
    out.aimSmoothness = config.aim_smoothness;
    // Keep smoothness as the primary UI control unless the advanced motion
    // override is explicitly enabled.
    out.motionMaxStepPx = config.motion_advanced_override_enabled
        ? config.motion_max_step_px
        : 0.0f;
    out.motionNearMaxStepPx = config.motion_advanced_override_enabled
        ? config.motion_near_max_step_px
        : 0.0f;
    out.motionNearRadiusPx = config.motion_near_radius_px;
    out.motionMaxSpeedPxS = config.motion_advanced_override_enabled
        ? config.motion_max_speed_px_s
        : 0.0f;
    out.motionMaxAccelPxS2 = config.motion_advanced_override_enabled
        ? config.motion_max_accel_px_s2
        : 0.0f;
    out.motionSteps = config.motion_advanced_override_enabled
        ? config.motion_steps
        : 0;
    out.motionReplanThresholdPx = config.motion_replan_threshold_px;
    out.motionReplanBlend = config.motion_replan_blend;
    out.lockStartMaxErrorPx = config.lock_start_max_error_px;
    return out;
}
