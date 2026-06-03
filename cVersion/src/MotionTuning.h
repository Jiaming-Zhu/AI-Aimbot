#pragma once

#include "MotionLimiter.h"

#include <algorithm>
#include <cmath>

struct MotionTuning {
    MotionLimiterConfig limiter;
    int motionSteps = 12;
    float replanThresholdPx = 35.0f;
    float replanBlend = 0.35f;
};

inline float MotionLerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline MotionTuning MotionTuningFromSmoothness(int smoothness) {
    const int clamped = std::max(1, std::min(100, smoothness));
    const float t = static_cast<float>(clamped - 1) / 99.0f;

    MotionTuning tuning;
    tuning.limiter.maxStepPx = MotionLerp(11.0f, 2.0f, t);
    tuning.limiter.nearMaxStepPx = MotionLerp(5.5f, 0.9f, t);
    tuning.limiter.nearRadiusPx = 40.0f;
    tuning.limiter.maxSpeedPxS = MotionLerp(3000.0f, 800.0f, t);
    tuning.limiter.maxAccelPxS2 = MotionLerp(42000.0f, 9000.0f, t);
    tuning.motionSteps = static_cast<int>(std::round(MotionLerp(5.0f, 28.0f, t)));
    tuning.motionSteps = std::max(1, std::min(80, tuning.motionSteps));
    tuning.replanThresholdPx = 35.0f;
    tuning.replanBlend = 0.35f;
    return tuning;
}
