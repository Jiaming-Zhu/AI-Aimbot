#pragma once

#include "Common.h"

#include <algorithm>
#include <cmath>
#include <limits>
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
        const float dt = std::max(0.0f, dtSeconds);
        if (!options.requireReleaseToReacquire) {
            m_lockoutUntilReset = false;
        }
        if (m_lockoutUntilReset && options.requireReleaseToReacquire) {
            return std::nullopt;
        }

        updateTracks(detections, dt, options);

        if (m_hasActive) {
            TrackState* active = findTrack(m_activeTrackId);
            if (active) {
                if (!active->lost) {
                    if (!options.strictLock) {
                        maybeSwitchActive(centerX, centerY, options);
                        active = findTrack(m_activeTrackId);
                    }
                    if (!active) {
                        return std::nullopt;
                    }
                    return makeObservation(*active, false);
                }

                if (active->lostTime <= options.maxLostTimeSec) {
                    return makeObservation(*active, true);
                }

                if (options.requireReleaseToReacquire) {
                    m_lockoutUntilReset = true;
                    return std::nullopt;
                }
            } else if (options.requireReleaseToReacquire) {
                m_lockoutUntilReset = true;
                return std::nullopt;
            }

            m_hasActive = false;
            m_activeTrackId = -1;
        }

        TrackState* selected = chooseBestAvailableTrack(centerX, centerY, options);
        if (!selected) {
            return std::nullopt;
        }

        m_hasActive = true;
        m_activeTrackId = selected->id;
        return makeObservation(*selected, false);
    }

    void reset() {
        m_tracks.clear();
        m_hasActive = false;
        m_activeTrackId = -1;
        m_nextTrackId = 1;
        m_lockoutUntilReset = false;
    }

    int activeTrackId() const { return m_activeTrackId; }

    std::vector<TrackedTarget> trackedTargets() const {
        std::vector<TrackedTarget> targets;
        targets.reserve(m_tracks.size());
        for (const auto& track : m_tracks) {
            TrackedTarget target;
            target.trackId = track.id;
            target.aimPoint = track.aimPoint;
            target.detection = track.detection;
            target.freshDetection = track.freshDetection;
            target.lowConfidenceUpdate = track.lowConfidenceUpdate;
            target.lost = track.lost;
            target.active = m_hasActive && track.id == m_activeTrackId;
            target.lostTime = track.lostTime;
            target.age = track.age;
            target.hits = track.hits;
            targets.push_back(target);
        }
        return targets;
    }

private:
    struct TrackState {
        int id = -1;
        Detection detection{};
        cv::Point2f rawAimPoint{};
        cv::Point2f aimPoint{};
        cv::Point2f velocity{};
        bool lost = false;
        bool freshDetection = false;
        bool lowConfidenceUpdate = false;
        float lostTime = 0.0f;
        int age = 0;
        int hits = 0;
    };

    struct MatchCandidate {
        size_t trackIndex = 0;
        int detectionIndex = -1;
        float score = 0.0f;
    };

    static bool acceptsClass(const Detection& det, const TargetTrackerOptions& options) {
        return options.classFilter < 0 || det.class_id == options.classFilter;
    }

    static float boxIou(const cv::Rect& a, const cv::Rect& b) {
        const int x1 = std::max(a.x, b.x);
        const int y1 = std::max(a.y, b.y);
        const int x2 = std::min(a.x + a.width, b.x + b.width);
        const int y2 = std::min(a.y + a.height, b.y + b.height);
        const int iw = std::max(0, x2 - x1);
        const int ih = std::max(0, y2 - y1);
        const float inter = static_cast<float>(iw * ih);
        const float areaA = static_cast<float>(std::max(0, a.width) * std::max(0, a.height));
        const float areaB = static_cast<float>(std::max(0, b.width) * std::max(0, b.height));
        const float uni = areaA + areaB - inter;
        return uni > 0.0f ? inter / uni : 0.0f;
    }

    static float distanceSq(const cv::Point2f& a, const cv::Point2f& b) {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        return dx * dx + dy * dy;
    }

    static bool passesStrictActiveGate(
        const TrackState& track,
        float distSq,
        float iou,
        const TargetTrackerOptions& options)
    {
        const float boxScale =
            std::sqrt(static_cast<float>(std::max(1, track.detection.getArea())));
        const float strictDistance =
            std::min(options.matchDistancePx, std::max(24.0f, boxScale * 0.85f));
        const float strictIou = std::max(options.matchIouThreshold, 0.15f);
        const float strictDistanceSq = strictDistance * strictDistance;
        return distSq <= strictDistanceSq || iou >= strictIou;
    }

    static float selectionScore(
        const Detection& det,
        float centerX,
        float centerY,
        const TargetTrackerOptions& options)
    {
        const cv::Point2f aim = det.getAimPoint(options.aimOffsetY);
        const float dx = aim.x - centerX;
        const float dy = aim.y - centerY;
        const float dist = std::sqrt(dx * dx + dy * dy);
        const float distanceScale = std::max(1.0f, options.matchDistancePx);
        const float closeScore = 1.0f / (1.0f + dist / distanceScale);
        const float areaScore = std::min(1.0f, std::sqrt(static_cast<float>(det.getArea())) / 240.0f);

        switch (options.selectionMode) {
            case 1:
                return det.confidence + closeScore * 0.15f + areaScore * 0.05f;
            case 2:
                return areaScore + det.confidence * 0.15f + closeScore * 0.05f;
            case 0:
            default:
                return closeScore + det.confidence * 0.10f + areaScore * 0.05f;
        }
    }

    std::vector<int> collectCandidates(
        const std::vector<Detection>& detections,
        const TargetTrackerOptions& options) const
    {
        std::vector<int> candidates;
        for (size_t i = 0; i < detections.size(); ++i) {
            const Detection& det = detections[i];
            if (!acceptsClass(det, options)) continue;
            if (det.confidence < options.lowConfThreshold) continue;
            if (det.box.width <= 1 || det.box.height <= 1) continue;
            candidates.push_back(static_cast<int>(i));
        }
        return candidates;
    }

    void updateTracks(
        const std::vector<Detection>& detections,
        float dt,
        const TargetTrackerOptions& options)
    {
        const std::vector<int> candidates = collectCandidates(detections, options);
        for (auto& track : m_tracks) {
            track.freshDetection = false;
            track.lowConfidenceUpdate = false;
        }

        std::vector<MatchCandidate> possibleMatches;
        possibleMatches.reserve(m_tracks.size() * candidates.size());
        const float maxDistanceSq = options.matchDistancePx * options.matchDistancePx;
        const float predictionDt = std::min(dt, 0.1f);

        for (size_t trackIndex = 0; trackIndex < m_tracks.size(); ++trackIndex) {
            const TrackState& track = m_tracks[trackIndex];
            const cv::Point2f predictedAim = track.rawAimPoint + track.velocity * predictionDt;

            for (int detectionIndex : candidates) {
                const Detection& det = detections[detectionIndex];
                const cv::Point2f aim = det.getAimPoint(options.aimOffsetY);
                const float distSq = distanceSq(aim, predictedAim);
                const float iou = boxIou(det.box, track.detection.box);
                const bool strictActiveMatch =
                    options.strictLock && m_hasActive && track.id == m_activeTrackId;
                if (strictActiveMatch) {
                    if (!passesStrictActiveGate(track, distSq, iou, options)) continue;
                } else if (distSq > maxDistanceSq && iou < options.matchIouThreshold) {
                    continue;
                }

                const float distanceScore =
                    1.0f - std::min(1.0f, std::sqrt(distSq) / std::max(1.0f, options.matchDistancePx));
                const float score = iou * 1.5f + distanceScore + det.confidence * 0.10f;
                possibleMatches.push_back({trackIndex, detectionIndex, score});
            }
        }

        std::sort(
            possibleMatches.begin(),
            possibleMatches.end(),
            [](const MatchCandidate& a, const MatchCandidate& b) {
                return a.score > b.score;
            });

        std::vector<bool> usedTracks(m_tracks.size(), false);
        std::vector<bool> usedDetections(detections.size(), false);

        for (const auto& match : possibleMatches) {
            if (usedTracks[match.trackIndex] || usedDetections[match.detectionIndex]) continue;
            applyDetectionToTrack(
                m_tracks[match.trackIndex],
                detections[match.detectionIndex],
                dt,
                options);
            usedTracks[match.trackIndex] = true;
            usedDetections[match.detectionIndex] = true;
        }

        for (size_t i = 0; i < m_tracks.size(); ++i) {
            if (usedTracks[i]) continue;
            TrackState& track = m_tracks[i];
            track.lost = true;
            track.lostTime += dt;
            ++track.age;
        }

        m_tracks.erase(
            std::remove_if(
                m_tracks.begin(),
                m_tracks.end(),
                [&](const TrackState& track) {
                    if (track.lostTime <= options.maxLostTimeSec) return false;
                    return !(options.requireReleaseToReacquire && m_hasActive && track.id == m_activeTrackId);
                }),
            m_tracks.end());

        for (int detectionIndex : candidates) {
            if (usedDetections[detectionIndex]) continue;
            const Detection& det = detections[detectionIndex];
            if (det.confidence < options.confThreshold) continue;
            createTrack(det, options);
        }
    }

    void applyDetectionToTrack(
        TrackState& track,
        const Detection& det,
        float dt,
        const TargetTrackerOptions& options)
    {
        const cv::Point2f newRawAim = det.getAimPoint(options.aimOffsetY);
        if (dt > 0.0001f) {
            track.velocity = (newRawAim - track.rawAimPoint) * (1.0f / dt);
        } else {
            track.velocity = {};
        }

        track.detection = det;
        track.rawAimPoint = newRawAim;
        track.aimPoint = newRawAim;
        track.lost = false;
        track.freshDetection = true;
        track.lowConfidenceUpdate = det.confidence < options.confThreshold;
        track.lostTime = 0.0f;
        ++track.age;
        ++track.hits;
    }

    void createTrack(const Detection& det, const TargetTrackerOptions& options) {
        TrackState track;
        track.id = m_nextTrackId++;
        track.detection = det;
        track.rawAimPoint = det.getAimPoint(options.aimOffsetY);
        track.aimPoint = track.rawAimPoint;
        track.velocity = {};
        track.lost = false;
        track.freshDetection = true;
        track.lowConfidenceUpdate = false;
        track.lostTime = 0.0f;
        track.age = 1;
        track.hits = 1;
        m_tracks.push_back(track);
    }

    TrackState* findTrack(int trackId) {
        for (auto& track : m_tracks) {
            if (track.id == trackId) return &track;
        }
        return nullptr;
    }

    TrackState* chooseBestAvailableTrack(
        float centerX,
        float centerY,
        const TargetTrackerOptions& options)
    {
        TrackState* best = nullptr;
        float bestScore = -std::numeric_limits<float>::max();
        for (auto& track : m_tracks) {
            if (track.lost) continue;
            if (track.detection.confidence < options.confThreshold) continue;

            const float score = selectionScore(track.detection, centerX, centerY, options);
            if (score > bestScore) {
                bestScore = score;
                best = &track;
            }
        }
        return best;
    }

    void maybeSwitchActive(
        float centerX,
        float centerY,
        const TargetTrackerOptions& options)
    {
        TrackState* active = findTrack(m_activeTrackId);
        TrackState* challenger = chooseBestAvailableTrack(centerX, centerY, options);
        if (!active || !challenger || challenger->id == active->id) return;

        const float activeScore =
            selectionScore(active->detection, centerX, centerY, options) + options.activeTrackBonus;
        const float challengerScore = selectionScore(challenger->detection, centerX, centerY, options);
        if (challengerScore > activeScore * (1.0f + options.switchMargin)) {
            m_activeTrackId = challenger->id;
        }
    }

    static TargetObservation makeObservation(const TrackState& track, bool lostHold) {
        TargetObservation observation;
        observation.trackId = track.id;
        observation.aimPoint = track.aimPoint;
        observation.detection = track.detection;
        observation.freshDetection = track.freshDetection && !lostHold;
        observation.lowConfidenceUpdate = track.lowConfidenceUpdate;
        observation.lostHold = lostHold;
        return observation;
    }

    std::vector<TrackState> m_tracks;
    bool m_hasActive = false;
    bool m_lockoutUntilReset = false;
    int m_activeTrackId = -1;
    int m_nextTrackId = 1;
};
