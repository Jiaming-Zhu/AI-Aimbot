#pragma once

#include <algorithm>
#include <cmath>
#include <utility>

class OneEuroFilterAxis {
public:
    OneEuroFilterAxis(float minCutoff = 2.0f, float beta = 0.05f, float derivativeCutoff = 1.0f)
        : m_minCutoff(minCutoff), m_beta(beta), m_derivativeCutoff(derivativeCutoff) {}

    void setParams(float minCutoff, float beta, float derivativeCutoff) {
        m_minCutoff = std::max(0.001f, minCutoff);
        m_beta = std::max(0.0f, beta);
        m_derivativeCutoff = std::max(0.001f, derivativeCutoff);
    }

    void reset() {
        m_valueInitialized = false;
        m_derivativeInitialized = false;
        m_previousRaw = 0.0f;
    }

    float filter(float value, float dtSeconds) {
        const float dt = std::max(0.0001f, dtSeconds);
        const float derivative = m_valueInitialized ? (value - m_previousRaw) / dt : 0.0f;
        const float smoothedDerivative = lowPass(
            derivative,
            alpha(m_derivativeCutoff, dt),
            m_smoothedDerivative,
            m_derivativeInitialized);

        const float cutoff = m_minCutoff + m_beta * std::fabs(smoothedDerivative);
        const float result = lowPass(value, alpha(cutoff, dt), m_smoothedValue, m_valueInitialized);
        m_previousRaw = value;
        return result;
    }

private:
    static float alpha(float cutoff, float dt) {
        constexpr float twoPi = 6.28318530717958647692f;
        const float tau = 1.0f / (twoPi * std::max(0.001f, cutoff));
        return 1.0f / (1.0f + tau / dt);
    }

    static float lowPass(float value, float blend, float& state, bool& initialized) {
        if (!initialized) {
            state = value;
            initialized = true;
            return value;
        }
        state = blend * value + (1.0f - blend) * state;
        return state;
    }

    float m_minCutoff;
    float m_beta;
    float m_derivativeCutoff;
    float m_previousRaw = 0.0f;
    float m_smoothedValue = 0.0f;
    float m_smoothedDerivative = 0.0f;
    bool m_valueInitialized = false;
    bool m_derivativeInitialized = false;
};

class OneEuroPointFilter {
public:
    void setParams(float minCutoff, float beta, float derivativeCutoff) {
        m_x.setParams(minCutoff, beta, derivativeCutoff);
        m_y.setParams(minCutoff, beta, derivativeCutoff);
    }

    void reset() {
        m_x.reset();
        m_y.reset();
    }

    std::pair<float, float> filter(const std::pair<float, float>& point, float dtSeconds) {
        return {m_x.filter(point.first, dtSeconds), m_y.filter(point.second, dtSeconds)};
    }

private:
    OneEuroFilterAxis m_x;
    OneEuroFilterAxis m_y;
};
