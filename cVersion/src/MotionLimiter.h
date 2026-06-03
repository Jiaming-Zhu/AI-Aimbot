#pragma once

#include <algorithm>
#include <cmath>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

struct MotionVec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline MotionVec2 operator+(MotionVec2 a, MotionVec2 b) {
    return {a.x + b.x, a.y + b.y};
}

inline MotionVec2 operator-(MotionVec2 a, MotionVec2 b) {
    return {a.x - b.x, a.y - b.y};
}

inline MotionVec2 operator*(MotionVec2 value, float scalar) {
    return {value.x * scalar, value.y * scalar};
}

inline float MotionLength(MotionVec2 value) {
    return std::sqrt(value.x * value.x + value.y * value.y);
}

inline MotionVec2 MotionClampLength(MotionVec2 value, float maxLength) {
    if (maxLength <= 0.0f) {
        return value;
    }
    const float len = MotionLength(value);
    if (len <= maxLength || len <= 0.0001f) {
        return value;
    }
    return value * (maxLength / len);
}

struct MotionLimiterConfig {
    float maxStepPx = 6.0f;
    float nearMaxStepPx = 2.5f;
    float nearRadiusPx = 40.0f;
    float maxSpeedPxS = 1800.0f;
    float maxAccelPxS2 = 24000.0f;
};

class MotionLimiter {
public:
    MotionVec2 limit(MotionVec2 desired, const MotionLimiterConfig& config, float dtSeconds) {
        if (dtSeconds <= 0.0f) {
            dtSeconds = 0.001f;
        }

        MotionVec2 step = desired;
        const float desiredLength = MotionLength(desired);
        float maxStep = std::max(0.0f, config.maxStepPx);
        if (desiredLength <= std::max(1.0f, config.nearRadiusPx) && config.nearMaxStepPx > 0.0f) {
            maxStep = std::min(maxStep > 0.0f ? maxStep : config.nearMaxStepPx,
                               config.nearMaxStepPx);
        }
        step = MotionClampLength(step, maxStep);

        if (config.maxSpeedPxS > 0.0f) {
            step = MotionClampLength(step, config.maxSpeedPxS * dtSeconds);
        }

        if (config.maxAccelPxS2 > 0.0f) {
            const MotionVec2 desiredVelocity = step * (1.0f / dtSeconds);
            MotionVec2 deltaVelocity = desiredVelocity - m_velocity;
            deltaVelocity = MotionClampLength(deltaVelocity, config.maxAccelPxS2 * dtSeconds);
            const MotionVec2 nextVelocity = m_velocity + deltaVelocity;
            step = (m_velocity + nextVelocity) * (0.5f * dtSeconds);
            m_velocity = nextVelocity;
        } else {
            m_velocity = step * (1.0f / dtSeconds);
        }

        return step;
    }

    void reset() {
        m_velocity = {};
    }

private:
    MotionVec2 m_velocity{};
};
