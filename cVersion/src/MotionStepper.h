#pragma once

#include "MotionTypes.h"

#include <algorithm>
#include <cmath>
#include <vector>

struct MotionStepperConfig {
    int steps = 12;
    bool bezierEnabled = true;
    float curveStrength = 0.16f;
};

class MotionStepper {
public:
    void replan(MotionVec2 desiredMove, const MotionStepperConfig& config) {
        buildPath(desiredMove, config);
    }

    MotionVec2 next() {
        if (m_index >= m_remaining.size()) {
            return {};
        }
        return m_remaining[m_index++];
    }

    bool empty() const {
        return m_index >= m_remaining.size();
    }

    void reset() {
        m_remaining.clear();
        m_index = 0;
    }

private:
    static MotionVec2 cubic(MotionVec2 p0, MotionVec2 p1, MotionVec2 p2, MotionVec2 p3, float t) {
        const float u = 1.0f - t;
        return p0 * (u * u * u) +
               p1 * (3.0f * u * u * t) +
               p2 * (3.0f * u * t * t) +
               p3 * (t * t * t);
    }

    void buildPath(MotionVec2 desiredMove, const MotionStepperConfig& config) {
        const int steps = std::max(1, std::min(80, config.steps));
        m_remaining.clear();
        m_remaining.reserve(static_cast<size_t>(steps));
        m_index = 0;

        MotionVec2 previous{};
        const float strength = std::max(0.0f, config.curveStrength);
        const MotionVec2 p0{};
        const MotionVec2 p3 = desiredMove;
        const MotionVec2 p1{desiredMove.x * strength, 0.0f};
        const MotionVec2 p2{desiredMove.x * (1.0f - strength), desiredMove.y};

        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const MotionVec2 point = config.bezierEnabled
                ? cubic(p0, p1, p2, p3, t)
                : desiredMove * t;
            m_remaining.push_back(point - previous);
            previous = point;
        }
    }

    std::vector<MotionVec2> m_remaining;
    size_t m_index = 0;
};
