#pragma once

#include "Config.h"
#include "ControlDeadzone.h"
#include "ControlTypes.h"
#include "MotionStepper.h"
#include "PIDController.h"

#include <algorithm>
#include <cstdint>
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
            m_lastTargetVersion = 0;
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

        const int smoothness = std::max(0, std::min(config.aimSmoothness, 100));
        const std::uint64_t version = snapshot.targetVersion;
        const bool versionedSnapshot = version != 0;
        const bool sameVersion = versionedSnapshot && version == m_lastTargetVersion;

        MotionVec2 move{};
        if (sameVersion) {
            output.pidDx = m_lastDesiredMove.x;
            output.pidDy = m_lastDesiredMove.y;
            if (smoothness > 0) {
                move = m_stepper.next();
            }
        } else {
            m_pidX.setParams(config.pidKp, config.pidKi, config.pidKd,
                             config.pidMaxIntegral, config.pidMaxOutput);
            m_pidY.setParams(config.pidKp, config.pidKi, config.pidKd,
                             config.pidMaxIntegral, config.pidMaxOutput);

            const MotionVec2 desired{m_pidX.compute(errorX), m_pidY.compute(errorY)};
            m_lastDesiredMove = desired;
            output.pidDx = desired.x;
            output.pidDy = desired.y;

            if (smoothness > 0) {
                MotionStepperConfig stepperConfig;
                stepperConfig.steps = PathStepsForDesiredMove(smoothness, desired);
                stepperConfig.bezierEnabled = config.bezierEnabled;
                stepperConfig.curveStrength = std::max(0.0f, config.bezierCurveStrength);
                m_stepper.replan(desired, stepperConfig);
                move = m_stepper.next();
            } else {
                m_stepper.reset();
                move = desired;
            }

            if (versionedSnapshot) {
                m_lastTargetVersion = version;
            } else {
                m_lastTargetVersion = 0;
            }
        }

        output.dx = move.x;
        output.dy = move.y;
        output.limitedDx = move.x;
        output.limitedDy = move.y;

        output.residualBeforeX = m_residualX;
        output.residualBeforeY = m_residualY;
        m_residualX += move.x;
        m_residualY += move.y;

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
        m_lastTargetVersion = 0;
    }

private:
    static int SmoothnessToPathSteps(int smoothness) {
        const int clamped = std::max(1, std::min(smoothness, 100));
        const float t = static_cast<float>(clamped - 1) / 99.0f;
        return std::max(1, static_cast<int>(std::round(1.0f + 31.0f * t)));
    }

    static int PathStepsForDesiredMove(int smoothness, MotionVec2 desiredMove) {
        const int requestedSteps = SmoothnessToPathSteps(smoothness);
        const float moveLength = MotionLength(desiredMove);
        if (moveLength <= 0.001f) {
            return 1;
        }

        constexpr float kMinimumUsefulStepPx = 1.0f;
        const int stepsAllowedByMagnitude = std::max(
            1,
            static_cast<int>(std::ceil(moveLength / kMinimumUsefulStepPx)));
        return std::max(1, std::min(requestedSteps, stepsAllowedByMagnitude));
    }

    void resetMotionOnly() {
        m_stepper.reset();
        m_residualX = 0.0f;
        m_residualY = 0.0f;
        m_lastTargetVersion = 0;
        m_lastDesiredMove = {};
    }

    PIDController m_pidX;
    PIDController m_pidY;
    MotionStepper m_stepper;
    float m_residualX = 0.0f;
    float m_residualY = 0.0f;
    int m_lastTrackId = -1;
    std::uint64_t m_lastTargetVersion = 0;
    MotionVec2 m_lastDesiredMove{};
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
    out.lockStartMaxErrorPx = config.lock_start_max_error_px;
    return out;
}
