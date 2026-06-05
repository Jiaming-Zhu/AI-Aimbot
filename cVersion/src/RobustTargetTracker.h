#pragma once

#include "Common.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

struct TargetTrackerOptions {
    float confThreshold = 0.25f;
    float lowConfThreshold = 0.10f;
    int classFilter = -1;
    int selectionMode = 0;
    float aimOffsetY = 0.2f;
    float matchDistancePx = 120.0f;
    float matchIouThreshold = 0.02f;
    // Deprecated compatibility knobs ignored by Aimmy-style sticky tracking.
    float maxLostTimeSec = 0.08f;
    float activeTrackBonus = 0.50f;
    float switchMargin = 0.10f;
    bool strictLock = true;
    bool requireReleaseToReacquire = true;
};

struct TargetObservation {
    int trackId = -1;
    cv::Point2f aimPoint{};
    Detection detection{};
    bool freshDetection = false;
    bool lowConfidenceUpdate = false;
    bool lostHold = false;
    bool suppressed = false;
};

struct TrackedTarget {
    int trackId = -1;
    cv::Point2f aimPoint{};
    Detection detection{};
    bool freshDetection = false;
    bool lowConfidenceUpdate = false;
    bool lost = false;
    bool active = false;
    float lostTime = 0.0f;
    int age = 0;
    int hits = 0;
};

class RobustTargetTracker {
public:
    std::optional<TargetObservation> update(
        const std::vector<Detection>& detections,
        float centerX,
        float centerY,
        float dtSeconds,
        const TargetTrackerOptions& options)
    {
        (void)dtSeconds;
        if (!m_hasActive) {
            const int highIndex = nearestHighConfidenceDetection(
                detections, centerX, centerY, options);
            if (highIndex < 0) {
                return std::nullopt;
            }
            createTrack(detections[static_cast<size_t>(highIndex)], options);
            return makeObservation(m_active, false, false);
        }

        beginFrame();

        const int sameIndex = nearestSameDetection(detections, options);
        if (sameIndex >= 0) {
            applyDetection(detections[static_cast<size_t>(sameIndex)], options);
            m_consecutiveMismatches = 0;
            return makeObservation(m_active, false, false);
        }

        const int highIndex = nearestHighConfidenceDetection(
            detections, centerX, centerY, options);
        if (highIndex >= 0) {
            const Detection& candidate = detections[static_cast<size_t>(highIndex)];
            ++m_consecutiveMismatches;
            const cv::Point2f candidateAim = candidate.getAimPoint(options.aimOffsetY);
            if (distance(candidateAim, {centerX, centerY}) < options.matchDistancePx * 0.5f ||
                m_consecutiveMismatches >= 3) {
                createTrack(candidate, options);
                return makeObservation(m_active, false, false);
            }

            m_active.lost = false;
            ++m_active.age;
            return makeObservation(m_active, false, true);
        }

        m_consecutiveMismatches = 0;
        return ghostOrExpire();
    }

    void reset() {
        m_active = {};
        m_hasActive = false;
        m_nextTrackId = 1;
        m_consecutiveMismatches = 0;
    }

    int activeTrackId() const {
        return m_hasActive ? m_active.id : -1;
    }

    std::vector<TrackedTarget> trackedTargets() const {
        if (!m_hasActive) {
            return {};
        }

        TrackedTarget target;
        target.trackId = m_active.id;
        target.aimPoint = m_active.aimPoint;
        target.detection = m_active.detection;
        target.freshDetection = m_active.freshDetection;
        target.lowConfidenceUpdate = m_active.lowConfidenceUpdate;
        target.lost = m_active.lost;
        target.active = true;
        target.lostTime = static_cast<float>(m_active.missingFrames);
        target.age = m_active.age;
        target.hits = m_active.hits;
        return {target};
    }

private:
    struct TrackState {
        int id = -1;
        Detection realDetection{};
        Detection detection{};
        cv::Point2f realAimPoint{};
        cv::Point2f aimPoint{};
        cv::Point2f velocityPxPerFrame{};
        bool lost = false;
        bool freshDetection = false;
        bool lowConfidenceUpdate = false;
        int missingFrames = 0;
        int age = 0;
        int hits = 0;
    };

    static bool acceptsClass(const Detection& det, const TargetTrackerOptions& options) {
        return options.classFilter < 0 || det.class_id == options.classFilter;
    }

    static bool hasUsableBox(const Detection& det) {
        return det.box.width > 1 && det.box.height > 1;
    }

    static float distanceSq(const cv::Point2f& a, const cv::Point2f& b) {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        return dx * dx + dy * dy;
    }

    static float distance(const cv::Point2f& a, const cv::Point2f& b) {
        return std::sqrt(distanceSq(a, b));
    }

    static float clampFloat(float value, float low, float high) {
        return std::max(low, std::min(value, high));
    }

    int nearestHighConfidenceDetection(
        const std::vector<Detection>& detections,
        float centerX,
        float centerY,
        const TargetTrackerOptions& options) const
    {
        int bestIndex = -1;
        float bestDistSq = 0.0f;
        const cv::Point2f center{centerX, centerY};
        for (size_t i = 0; i < detections.size(); ++i) {
            const Detection& det = detections[i];
            if (!acceptsClass(det, options)) continue;
            if (!hasUsableBox(det)) continue;
            if (det.confidence < options.confThreshold) continue;

            const float distSq = distanceSq(det.getAimPoint(options.aimOffsetY), center);
            if (bestIndex < 0 || distSq < bestDistSq) {
                bestIndex = static_cast<int>(i);
                bestDistSq = distSq;
            }
        }
        return bestIndex;
    }

    int nearestSameDetection(
        const std::vector<Detection>& detections,
        const TargetTrackerOptions& options) const
    {
        int bestIndex = -1;
        float bestDistSq = 0.0f;
        for (size_t i = 0; i < detections.size(); ++i) {
            const Detection& det = detections[i];
            if (!acceptsClass(det, options)) continue;
            if (!hasUsableBox(det)) continue;
            if (det.confidence < options.lowConfThreshold) continue;
            if (!isSameTarget(det, options)) continue;

            const float distSq = distanceSq(det.getAimPoint(options.aimOffsetY), m_active.aimPoint);
            if (bestIndex < 0 || distSq < bestDistSq) {
                bestIndex = static_cast<int>(i);
                bestDistSq = distSq;
            }
        }
        return bestIndex;
    }

    bool isSameTarget(const Detection& candidate, const TargetTrackerOptions& options) const {
        if (!m_hasActive) return false;

        const int oldArea = std::max(1, m_active.realDetection.getArea());
        const int newArea = std::max(1, candidate.getArea());
        const float sizeRatio =
            static_cast<float>(std::min(oldArea, newArea)) /
            static_cast<float>(std::max(oldArea, newArea));
        if (sizeRatio <= 0.5f) return false;

        const float matchRadius = std::sqrt(static_cast<float>(oldArea)) * 3.0f;
        const cv::Point2f candidateAim = candidate.getAimPoint(options.aimOffsetY);
        return distance(candidateAim, m_active.aimPoint) < matchRadius;
    }

    void beginFrame() {
        m_active.freshDetection = false;
        m_active.lowConfidenceUpdate = false;
    }

    void createTrack(const Detection& det, const TargetTrackerOptions& options) {
        m_active = {};
        m_hasActive = true;
        m_active.id = m_nextTrackId++;
        m_active.realDetection = det;
        m_active.detection = det;
        m_active.realAimPoint = det.getAimPoint(options.aimOffsetY);
        m_active.aimPoint = m_active.realAimPoint;
        m_active.velocityPxPerFrame = {};
        m_active.lost = false;
        m_active.freshDetection = true;
        m_active.lowConfidenceUpdate = false;
        m_active.missingFrames = 0;
        m_active.age = 1;
        m_active.hits = 1;
        m_consecutiveMismatches = 0;
    }

    void applyDetection(const Detection& det, const TargetTrackerOptions& options) {
        const int oldArea = std::max(100, m_active.realDetection.getArea());
        const cv::Point2f newAim = det.getAimPoint(options.aimOffsetY);
        const cv::Point2f rawDelta = newAim - m_active.aimPoint;
        const float sizeFactor = clampFloat(10000.0f / static_cast<float>(oldArea), 1.0f, 3.0f);
        const float smoothing = clampFloat(0.7f + (sizeFactor - 1.0f) * 0.1f, 0.7f, 0.9f);

        m_active.velocityPxPerFrame =
            m_active.velocityPxPerFrame * smoothing + rawDelta * (1.0f - smoothing);
        m_active.realDetection = det;
        m_active.detection = det;
        m_active.realAimPoint = newAim;
        m_active.aimPoint = newAim;
        m_active.lost = false;
        m_active.freshDetection = true;
        m_active.lowConfidenceUpdate = det.confidence < options.confThreshold;
        m_active.missingFrames = 0;
        ++m_active.age;
        ++m_active.hits;
    }

    std::optional<TargetObservation> ghostOrExpire() {
        ++m_active.missingFrames;
        if (m_active.missingFrames > 3) {
            m_active = {};
            m_hasActive = false;
            return std::nullopt;
        }

        m_active.lost = true;
        m_active.freshDetection = false;
        m_active.lowConfidenceUpdate = false;
        m_active.aimPoint =
            m_active.realAimPoint + m_active.velocityPxPerFrame * static_cast<float>(m_active.missingFrames);
        m_active.detection = m_active.realDetection;
        m_active.detection.confidence =
            m_active.realDetection.confidence *
            std::max(0.0f, 1.0f - static_cast<float>(m_active.missingFrames) * 0.2f);
        ++m_active.age;
        return makeObservation(m_active, true, false);
    }

    static TargetObservation makeObservation(
        const TrackState& track,
        bool lostHold,
        bool suppressed)
    {
        TargetObservation observation;
        observation.trackId = track.id;
        observation.aimPoint = track.aimPoint;
        observation.detection = track.detection;
        observation.freshDetection = track.freshDetection && !lostHold && !suppressed;
        observation.lowConfidenceUpdate = track.lowConfidenceUpdate && !lostHold && !suppressed;
        observation.lostHold = lostHold;
        observation.suppressed = suppressed;
        return observation;
    }

    TrackState m_active;
    bool m_hasActive = false;
    int m_nextTrackId = 1;
    int m_consecutiveMismatches = 0;
};
