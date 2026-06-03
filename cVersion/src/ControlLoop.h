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
    void publishTarget(const ControlTargetSnapshot& snapshot);
    ControlLoopStats stats() const;

private:
    void run();

    AimbotControlEngine* m_engine = nullptr;
    MouseOutputRouter* m_mouseOutput = nullptr;
    std::thread m_thread;
    std::atomic<bool> m_running{false};
    mutable std::mutex m_mutex;
    ControlLoopConfig m_config;
    ControlTargetSnapshot m_latest;
    ControlLoopStats m_stats;
};

inline ControlLoopConfig ControlLoopConfigFromGlobal(const GlobalConfig& config) {
    ControlLoopConfig out;
    out.enabled = config.control_loop_enabled;
    out.outputTiming.targetTickMs = 2;
    out.outputTiming.minTickMs = 1;
    out.outputTiming.maxTickMs = 10;
    out.outputTiming.safetyMultiplier = 1.25f;
    out.engine = AimbotControlEngineConfigFromGlobal(config);
    return out;
}
