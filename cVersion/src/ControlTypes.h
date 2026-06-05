#pragma once

#include <cstdint>

struct ControlTargetSnapshot {
    bool valid = false;
    bool aimingActive = false;
    bool hotkeyPressed = false;
    bool windowOk = false;
    bool suppressOutput = false;
    float targetX = 0.0f;
    float targetY = 0.0f;
    float centerX = 0.0f;
    float centerY = 0.0f;
    float deadzoneRadiusPx = 0.0f;
    int trackId = -1;
    std::uint64_t targetVersion = 0;
};

struct AimbotControlOutput {
    float errorX = 0.0f;
    float errorY = 0.0f;
    float deadzoneRadiusPx = 0.0f;
    float pidDx = 0.0f;
    float pidDy = 0.0f;
    float dx = 0.0f;
    float dy = 0.0f;
    float limitedDx = 0.0f;
    float limitedDy = 0.0f;
    float residualBeforeX = 0.0f;
    float residualBeforeY = 0.0f;
    float residualAfterX = 0.0f;
    float residualAfterY = 0.0f;
    int quantizedX = 0;
    int quantizedY = 0;
    int trackId = -1;
    bool computed = false;
    bool insideDeadzone = false;
    bool shouldOutput = false;
};

struct ControlLoopStats {
    std::uint64_t ticks = 0;
    std::uint64_t outputs = 0;
    std::uint64_t outputOverruns = 0;
    float lastTickMs = 0.0f;
    float avgTickMs = 0.0f;
    float outputAvgMs = 0.0f;
    float outputP95Ms = 0.0f;
    int effectiveTickMs = 2;
    float lastOutputDx = 0.0f;
    float lastOutputDy = 0.0f;
    int lastQuantizedX = 0;
    int lastQuantizedY = 0;
    int lastTrackId = -1;
    bool lastShouldOutput = false;
    bool lastOutputOk = true;
    AimbotControlOutput lastControl{};
};
