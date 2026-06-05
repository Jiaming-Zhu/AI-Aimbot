#pragma once

#include <cmath>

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
