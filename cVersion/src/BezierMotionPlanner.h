#pragma once

#include <algorithm>
#include <cmath>
#include <utility>

struct BezierMotionConfig {
    bool enabled = true;
    float durationMs = 25.0f;
    float curveStrength = 0.25f;
    float replanThresholdPx = 12.0f;
};

class BezierMotionPlanner {
public:
    std::pair<float, float> nextMove(float desiredDx, float desiredDy, float dtSeconds, const BezierMotionConfig& config) {
        if (!config.enabled || config.durationMs <= 0.0f || dtSeconds <= 0.0f) {
            reset();
            m_lastStep = {desiredDx, desiredDy};
            return {desiredDx, desiredDy};
        }

        const Vec2 desired{desiredDx, desiredDy};
        if (!m_active || distance(m_end, desired) > config.replanThresholdPx) {
            plan(desired, config);
        }

        m_elapsedMs = std::min(m_durationMs, m_elapsedMs + dtSeconds * 1000.0f);
        const float t = m_durationMs > 0.0f ? std::min(1.0f, m_elapsedMs / m_durationMs) : 1.0f;
        const Vec2 point = cubic(t);
        const Vec2 delta = point - m_previousPoint;
        m_previousPoint = point;
        m_lastStep = delta;

        if (t >= 1.0f) {
            m_active = false;
        }

        return {delta.x, delta.y};
    }

    void reset() {
        m_active = false;
        m_elapsedMs = 0.0f;
        m_durationMs = 0.0f;
        m_start = {};
        m_control1 = {};
        m_control2 = {};
        m_end = {};
        m_previousPoint = {};
        m_lastStep = {};
    }

private:
    struct Vec2 {
        float x = 0.0f;
        float y = 0.0f;

        Vec2 operator+(const Vec2& other) const { return {x + other.x, y + other.y}; }
        Vec2 operator-(const Vec2& other) const { return {x - other.x, y - other.y}; }
        Vec2 operator*(float scalar) const { return {x * scalar, y * scalar}; }
    };

    static float length(const Vec2& value) {
        return std::sqrt(value.x * value.x + value.y * value.y);
    }

    static float distance(const Vec2& a, const Vec2& b) {
        return length(a - b);
    }

    static Vec2 normalizeOr(const Vec2& value, const Vec2& fallback) {
        const float len = length(value);
        if (len <= 0.0001f) {
            const float fallbackLen = length(fallback);
            return fallbackLen > 0.0001f ? fallback * (1.0f / fallbackLen) : Vec2{1.0f, 0.0f};
        }
        return value * (1.0f / len);
    }

    void plan(const Vec2& desired, const BezierMotionConfig& config) {
        m_active = true;
        m_elapsedMs = 0.0f;
        m_durationMs = std::max(1.0f, config.durationMs);
        m_start = {0.0f, 0.0f};
        m_end = desired;
        m_previousPoint = m_start;

        const float totalLength = length(desired);
        const float handleLength = totalLength * std::max(0.0f, config.curveStrength);
        const Vec2 incoming = normalizeOr(m_lastStep, desired);
        const Vec2 outgoing = normalizeOr(desired, incoming);

        m_control1 = m_start + incoming * handleLength;
        m_control2 = m_end - outgoing * handleLength;
    }

    Vec2 cubic(float t) const {
        const float u = 1.0f - t;
        return m_start * (u * u * u) +
               m_control1 * (3.0f * u * u * t) +
               m_control2 * (3.0f * u * t * t) +
               m_end * (t * t * t);
    }

    bool m_active = false;
    float m_elapsedMs = 0.0f;
    float m_durationMs = 0.0f;
    Vec2 m_start{};
    Vec2 m_control1{};
    Vec2 m_control2{};
    Vec2 m_end{};
    Vec2 m_previousPoint{};
    Vec2 m_lastStep{};
};
