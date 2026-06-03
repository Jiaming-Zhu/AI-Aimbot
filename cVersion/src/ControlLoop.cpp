#include "ControlLoop.h"

#include <chrono>

namespace {

float elapsedMs(const std::chrono::steady_clock::time_point& start,
                const std::chrono::steady_clock::time_point& end) {
    return std::chrono::duration<float, std::milli>(end - start).count();
}

} // namespace

ControlLoop::ControlLoop(AimbotControlEngine* engine, MouseOutputRouter* mouseOutput)
    : m_engine(engine),
      m_mouseOutput(mouseOutput) {
}

ControlLoop::~ControlLoop() {
    stop();
}

void ControlLoop::configure(const ControlLoopConfig& config) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_config = config;
}

void ControlLoop::start() {
    bool expected = false;
    if (!m_running.compare_exchange_strong(expected, true)) {
        return;
    }
    m_thread = std::thread(&ControlLoop::run, this);
}

void ControlLoop::stop() {
    bool expected = true;
    if (!m_running.compare_exchange_strong(expected, false)) {
        return;
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void ControlLoop::publishTarget(const ControlTargetSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_latest = snapshot;
}

ControlLoopStats ControlLoop::stats() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_stats;
}

void ControlLoop::run() {
    OutputTiming outputTiming;
    auto nextTick = std::chrono::steady_clock::now();
    auto lastTick = nextTick;

    while (m_running.load()) {
        ControlLoopConfig config;
        ControlTargetSnapshot snapshot;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            config = m_config;
            snapshot = m_latest;
        }

        const int effectiveTickMs = outputTiming.effectiveTickMs(config.outputTiming);
        nextTick += std::chrono::milliseconds(effectiveTickMs);
        std::this_thread::sleep_until(nextTick);

        const auto now = std::chrono::steady_clock::now();
        const float tickMs = elapsedMs(lastTick, now);
        lastTick = now;

        AimbotControlOutput control;
        bool outputOk = false;
        float outputMs = 0.0f;
        if (!config.enabled || !snapshot.valid || !snapshot.aimingActive ||
            !snapshot.hotkeyPressed || !snapshot.windowOk || !m_engine || !m_mouseOutput) {
            if (m_engine) {
                m_engine->reset();
            }
        } else {
            control = m_engine->update(snapshot, config.engine, tickMs / 1000.0f);
            if (control.shouldOutput) {
                const auto outputStart = std::chrono::steady_clock::now();
                outputOk = m_mouseOutput->movePixels(control.quantizedX, control.quantizedY);
                const auto outputEnd = std::chrono::steady_clock::now();
                outputMs = elapsedMs(outputStart, outputEnd);
                outputTiming.observeOutputMs(outputMs);
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stats.ticks++;
            m_stats.lastTickMs = tickMs;
            const float count = static_cast<float>(m_stats.ticks);
            m_stats.avgTickMs += (tickMs - m_stats.avgTickMs) / count;
            m_stats.effectiveTickMs = outputTiming.effectiveTickMs(config.outputTiming);
            m_stats.outputAvgMs = outputTiming.avgOutputMs();
            m_stats.outputP95Ms = outputTiming.p95OutputMs();
            m_stats.lastTrackId = snapshot.trackId;
            m_stats.lastControl = control;
            if (control.shouldOutput) {
                m_stats.outputs++;
                m_stats.lastOutputDx = control.limitedDx;
                m_stats.lastOutputDy = control.limitedDy;
                m_stats.lastQuantizedX = control.quantizedX;
                m_stats.lastQuantizedY = control.quantizedY;
                if (!outputOk || outputTiming.lastOutputOverran(m_stats.effectiveTickMs)) {
                    m_stats.outputOverruns++;
                }
            }
        }
    }

    if (m_engine) {
        m_engine->reset();
    }
}
