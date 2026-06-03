#pragma once

#include "Common.h"

#include <algorithm>
#include <cmath>

inline float computeControlDeadzoneRadiusPx(const Detection& detection, float deadzonePercent) {
    const float normalizedPercent = std::max(0.0f, std::min(100.0f, deadzonePercent)) / 100.0f;
    return normalizedPercent * static_cast<float>(std::max(0, detection.box.width));
}

inline bool isInsideControlDeadzone(float errorX, float errorY, float deadzoneRadiusPx) {
    if (deadzoneRadiusPx <= 0.0f) {
        return false;
    }

    const float radiusSq = deadzoneRadiusPx * deadzoneRadiusPx;
    const float errorSq = errorX * errorX + errorY * errorY;
    return errorSq <= radiusSq;
}
