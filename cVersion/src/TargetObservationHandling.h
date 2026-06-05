#pragma once

#include "KalmanTracker.h"

struct TargetObservationHandlingInput {
    bool hasObservation = false;
    bool suppressed = false;
    bool lostHold = false;
    bool hadCurrentTarget = false;
    bool hadActiveTrack = false;
    KalmanTracker::TrackingState previousTrackingState = KalmanTracker::TrackingState::LOST;
};

struct TargetObservationHandlingDecision {
    bool publishTarget = false;
    bool resetFilters = false;
    bool resetControl = false;
    bool clearActiveTrack = false;
    KalmanTracker::TrackingState trackingState = KalmanTracker::TrackingState::LOST;
};

inline TargetObservationHandlingDecision DecideTargetObservationHandling(
    const TargetObservationHandlingInput& input)
{
    TargetObservationHandlingDecision decision;
    if (!input.hasObservation) {
        decision.resetFilters = true;
        decision.resetControl = true;
        decision.clearActiveTrack = true;
        decision.trackingState = KalmanTracker::TrackingState::LOST;
        return decision;
    }

    if (input.suppressed) {
        decision.publishTarget = false;
        decision.trackingState = KalmanTracker::TrackingState::TRACKING;
        return decision;
    }

    decision.publishTarget = true;
    decision.trackingState = input.lostHold
        ? KalmanTracker::TrackingState::PREDICTING
        : KalmanTracker::TrackingState::TRACKING;
    return decision;
}
