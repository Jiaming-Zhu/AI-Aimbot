#pragma once

#include "AimbotControlEngine.h"
#include "ControlTypes.h"
#include "MouseOutput.h"
#include "OutputTiming.h"

#include <atomic>
#include <mutex>
#include <thread>

struct ControlLoopConfig {
    bool enabled = true;
    bool autoFireEnabled = true;
    int autoFireHotkey = 0x04;
    OutputTimingConfig outputTiming;
    AimbotControlEngineConfig engine;
};

class ControlLoop {
public:
    ControlLoop(AimbotControlEngine* engine, MouseOutputRouter* mouseOutput);
    ~ControlLoop();

    void configure(const ControlLoopConfig& config);
    void start();
    void stop();
    void setAutoFireHotkeyPressed(bool pressed);
    void publishTarget(const ControlTargetSnapshot& snapshot);
    ControlLoopStats stats() const;

private:
    void run();
    bool setAutoFireButtonHeld(bool held);
    bool autoFireCanPressLeft(const ControlLoopConfig& config) const;

    AimbotControlEngine* m_engine = nullptr;
    MouseOutputRouter* m_mouseOutput = nullptr;
    std::thread m_thread;
    std::atomic<bool> m_running{false};
    mutable std::mutex m_mutex;
    ControlLoopConfig m_config;
    ControlTargetSnapshot m_latest;
    ControlLoopStats m_stats;
    bool m_autoFireHotkeyPressed = false;
    bool m_autoFireButtonHeld = false;
};

inline ControlLoopConfig ControlLoopConfigFromGlobal(const GlobalConfig& config) {
    ControlLoopConfig out;
    out.enabled = config.control_loop_enabled;
    out.autoFireEnabled = config.auto_fire_enabled;
    out.autoFireHotkey = config.auto_fire_hotkey;
    out.outputTiming.targetTickMs = 2;
    out.outputTiming.minTickMs = 1;
    out.outputTiming.maxTickMs = 10;
    out.outputTiming.safetyMultiplier = 1.25f;
    out.engine = AimbotControlEngineConfigFromGlobal(config);
    return out;
}
