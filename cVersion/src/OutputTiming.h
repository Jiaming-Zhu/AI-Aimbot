#pragma once

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

struct OutputTimingConfig {
    int targetTickMs = 2;
    int minTickMs = 1;
    int maxTickMs = 10;
    float safetyMultiplier = 1.25f;
};

class OutputTiming {
public:
    void observeOutputMs(float ms) {
        if (ms < 0.0f) {
            ms = 0.0f;
        }
        if (m_samples.size() < kMaxSamples) {
            m_samples.push_back(ms);
        } else {
            m_samples[m_nextIndex] = ms;
            m_nextIndex = (m_nextIndex + 1) % kMaxSamples;
        }
        m_lastOutputMs = ms;
    }

    float avgOutputMs() const {
        if (m_samples.empty()) {
            return 0.0f;
        }
        const float sum = std::accumulate(m_samples.begin(), m_samples.end(), 0.0f);
        return sum / static_cast<float>(m_samples.size());
    }

    float p95OutputMs() const {
        if (m_samples.empty()) {
            return 0.0f;
        }
        std::vector<float> sorted = m_samples;
        std::sort(sorted.begin(), sorted.end());
        const size_t index = static_cast<size_t>(
            std::ceil(0.95f * static_cast<float>(sorted.size())) - 1.0f);
        return sorted[std::min(index, sorted.size() - 1)];
    }

    int effectiveTickMs(const OutputTimingConfig& config) const {
        const int target = clampTick(config.targetTickMs, config);
        if (m_samples.size() < 16) {
            return target;
        }
        const int fromP95 = static_cast<int>(std::ceil(
            p95OutputMs() * std::max(1.0f, config.safetyMultiplier)));
        return clampTick(std::max(target, fromP95), config);
    }

    bool lastOutputOverran(int effectiveTickMs) const {
        return m_lastOutputMs > static_cast<float>(effectiveTickMs);
    }

private:
    static int clampTick(int value, const OutputTimingConfig& config) {
        const int minTick = std::max(1, config.minTickMs);
        const int maxTick = std::max(minTick, config.maxTickMs);
        return std::max(minTick, std::min(maxTick, value));
    }

    static constexpr size_t kMaxSamples = 128;
    std::vector<float> m_samples;
    size_t m_nextIndex = 0;
    float m_lastOutputMs = 0.0f;
};
