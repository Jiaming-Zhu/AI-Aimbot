#include "ControlDeadzone.h"
#include "AimbotControlEngine.h"
#include "DebugLogFormatter.h"
#include "MotionStepper.h"
#include "OneEuroFilter.h"
#include "OverlayDetectionStyle.h"
#include "RobustTargetTracker.h"
#include "TargetObservationHandling.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>

namespace {

Detection makeDetection(int x, int y, int w, int h, float confidence, int classId = 0) {
    Detection det;
    det.class_id = classId;
    det.confidence = confidence;
    det.box = cv::Rect(x, y, w, h);
    return det;
}

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void requireNear(float actual, float expected, float tolerance, const char* message) {
    if (std::fabs(actual - expected) > tolerance) {
        std::cerr << message << ": actual=" << actual << " expected=" << expected
                  << " tolerance=" << tolerance << std::endl;
        throw std::runtime_error(message);
    }
}

void requireColor(OverlayRgbaColor actual,
                  OverlayRgbaColor expected,
                  const char* message) {
    if (!(actual == expected)) {
        std::cerr << message << ": actual=("
                  << static_cast<int>(actual.r) << ","
                  << static_cast<int>(actual.g) << ","
                  << static_cast<int>(actual.b) << ","
                  << static_cast<int>(actual.a) << ") expected=("
                  << static_cast<int>(expected.r) << ","
                  << static_cast<int>(expected.g) << ","
                  << static_cast<int>(expected.b) << ","
                  << static_cast<int>(expected.a) << ")" << std::endl;
        throw std::runtime_error(message);
    }
}

TargetTrackerOptions defaultTrackerOptions() {
    TargetTrackerOptions options;
    options.confThreshold = 0.40f;
    options.lowConfThreshold = 0.10f;
    options.aimOffsetY = 0.50f;
    options.matchDistancePx = 90.0f;
    options.maxLostTimeSec = 0.08f;
    options.activeTrackBonus = 0.60f;
    options.strictLock = true;
    options.requireReleaseToReacquire = true;
    return options;
}

ControlTargetSnapshot makeActiveControlSnapshot(float targetX,
                                                float targetY,
                                                std::uint64_t targetVersion = 1,
                                                int trackId = 7) {
    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = targetX;
    snapshot.targetY = targetY;
    snapshot.trackId = trackId;
    snapshot.targetVersion = targetVersion;
    return snapshot;
}

void requireSingleTrackState(const RobustTargetTracker& tracker,
                             bool active,
                             bool lost,
                             const char* message) {
    const auto tracks = tracker.trackedTargets();
    require(tracks.size() == 1, message);
    require(tracks[0].active == active, message);
    require(tracks[0].lost == lost, message);
}

void aimmyStickyAcquiresClosestTargetIgnoringConfidenceAndArea() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto selected = tracker.update(
        {
            makeDetection(315, 310, 20, 20, 0.41f),
            makeDetection(40, 170, 300, 300, 0.99f),
        },
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(selected.has_value(), "nearest high-confidence detection should create the sticky target");
    require(!selected->suppressed, "first acquisition should not be suppressed");
    requireNear(selected->aimPoint.x, 325.0f, 0.1f,
                "sticky acquire should ignore confidence and area after threshold");
    require(tracker.trackedTargets().size() == 1,
            "sticky tracker should maintain only one active target");
}

void aimmyStickyKeepsSameTargetWithinSizeScaledRadius() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a sticky target");

    auto second = tracker.update(
        {makeDetection(310, 280, 80, 80, 0.91f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(second.has_value(), "same target should update inside the size-scaled radius");
    require(second->trackId == first->trackId, "same target should keep the sticky track id");
    require(!second->suppressed, "same target update should not be suppressed");
    requireNear(second->aimPoint.x, 350.0f, 0.1f,
                "same target should follow the new aim point inside the size-scaled radius");
    require(tracker.trackedTargets().size() == 1,
            "same target update should not create a second inventory entry");
}

void aimmyStickySuppressesDifferentTargetUntilMismatchLimit() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire");

    auto suppressed = tracker.update(
        {makeDetection(0, 280, 80, 80, 0.96f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(suppressed.has_value(), "different target should return a suppressed observation");
    require(suppressed->suppressed, "different target should be suppressed before mismatch limit");
    require(suppressed->trackId == first->trackId,
            "suppressed observation should keep the old sticky track public identity");
    requireNear(suppressed->aimPoint.x, 290.0f, 0.1f,
                "suppressed observation should expose the old active aim point");
    requireSingleTrackState(tracker, true, false,
                            "suppression should keep one old active non-lost tracked target");
}

void aimmyStickySwitchesImmediatelyToVeryCenteredTarget() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(30, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire");

    auto centered = tracker.update(
        {makeDetection(295, 295, 50, 50, 0.92f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(centered.has_value(), "very centered mismatch should produce an observation");
    require(!centered->suppressed, "very centered mismatch should switch immediately");
    require(centered->trackId != first->trackId, "immediate switch should assign a new sticky id");
    requireNear(centered->aimPoint.x, 320.0f, 0.1f,
                "immediate switch should use the centered target");
}

void aimmyStickySwitchesAfterThreeMismatches() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire");

    for (int i = 0; i < 2; ++i) {
        auto suppressed = tracker.update(
            {makeDetection(i, 280, 80, 80, 0.96f)},
            320.0f,
            320.0f,
            1.0f / 60.0f,
            options);
        require(suppressed.has_value(), "mismatch before limit should return an observation");
        require(suppressed->suppressed, "mismatch before limit should be suppressed");
    }

    auto switched = tracker.update(
        {makeDetection(2, 280, 80, 80, 0.96f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(switched.has_value(), "third consecutive mismatch should switch");
    require(!switched->suppressed, "third consecutive mismatch should no longer be suppressed");
    require(switched->trackId != first->trackId, "third mismatch should acquire a new sticky id");
    requireNear(switched->aimPoint.x, 42.0f, 0.1f,
                "third mismatch should expose the new target aim point");
}

void aimmyStickyGhostsMissingTargetForThreeFramesWithVelocity() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire");

    auto moved = tracker.update(
        {makeDetection(270, 280, 80, 80, 0.92f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(moved.has_value(), "second detection should update velocity");

    auto ghost1 = tracker.update(
        {},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(ghost1.has_value(), "first missing frame should ghost");
    require(ghost1->lostHold, "first missing frame should be marked as lost hold");
    requireNear(ghost1->aimPoint.x, 314.875f, 0.1f,
                "first ghost should predict with smoothed pixels-per-frame velocity");
    requireNear(ghost1->detection.confidence, 0.736f, 0.001f,
                "first ghost should decay confidence by 20 percent from the last detection");

    auto ghost2 = tracker.update(
        {},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(ghost2.has_value(), "second missing frame should ghost");
    requireNear(ghost2->aimPoint.x, 319.75f, 0.1f,
                "second ghost should multiply velocity by missing frame count");

    auto ghost3 = tracker.update(
        {},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(ghost3.has_value(), "third missing frame should ghost");
    requireNear(ghost3->aimPoint.x, 324.625f, 0.1f,
                "third ghost should still predict from the last real aim point");
    requireSingleTrackState(tracker, true, true,
                            "ghosting should show one old active lost target");
}

void aimmyStickyReappearanceAfterGhostUsesPredictedAimForVelocity() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire");
    requireNear(first->aimPoint.x, 290.0f, 0.1f,
                "test setup should acquire target at aim x=290");

    auto moved = tracker.update(
        {makeDetection(270, 280, 80, 80, 0.92f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(moved.has_value(), "second detection should update velocity");
    require(moved->trackId == first->trackId, "moved target should keep the same track");
    requireNear(moved->aimPoint.x, 310.0f, 0.1f,
                "test setup should move target to aim x=310");

    for (int i = 0; i < 2; ++i) {
        require(tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options).has_value(),
                "first two missing frames should ghost");
    }
    auto ghost3 = tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options);
    require(ghost3.has_value(), "third missing frame should ghost");
    requireNear(ghost3->aimPoint.x, 324.625f, 0.1f,
                "third missing frame should predict near x=324.625");

    auto reacquired = tracker.update(
        {makeDetection(285, 280, 80, 80, 0.93f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(reacquired.has_value(), "reappearing target should produce an observation");
    require(reacquired->trackId == first->trackId,
            "reappearing target near the ghost should keep the same track");
    require(!reacquired->suppressed,
            "reappearing same target should not be suppressed");
    requireNear(reacquired->aimPoint.x, 325.0f, 0.1f,
                "reappearing detection should land near aim x=325");

    auto ghostAfterReappear = tracker.update(
        {},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(ghostAfterReappear.has_value(), "next missing frame should ghost");
    require(ghostAfterReappear->lostHold, "next missing frame should be a ghost hold");
    requireNear(ghostAfterReappear->aimPoint.x, 328.78f, 0.15f,
                "reappearance velocity should use the predicted aim instead of stale real aim");
}

void aimmyStickyReacquiresWithoutReleaseAfterGhostExpires() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();
    options.requireReleaseToReacquire = true;

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire");
    for (int i = 0; i < 3; ++i) {
        require(tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options).has_value(),
                "first three missing frames should ghost");
    }
    auto expired = tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options);
    require(!expired.has_value(), "fourth missing frame should expire the ghost");
    require(tracker.trackedTargets().empty(), "expired ghost should clear tracked target state");

    auto reacquired = tracker.update(
        {makeDetection(80, 280, 80, 80, 0.95f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(reacquired.has_value(), "new sticky path should reacquire without release lockout");
    require(!reacquired->suppressed, "reacquired target should not be suppressed");
    require(reacquired->trackId != first->trackId, "reacquire after expiry should start a new sticky id");
}

void lowConfidenceSameTargetCanUpdateButCannotStealOrSuppress() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto lowOnly = tracker.update(
        {makeDetection(295, 295, 50, 50, 0.20f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(!lowOnly.has_value(), "low-confidence detection should not create a sticky target");

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "high-confidence detection should create a sticky target");

    auto lowSame = tracker.update(
        {makeDetection(258, 284, 80, 80, 0.22f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(lowSame.has_value(), "same low-confidence detection should update the current target");
    require(!lowSame->suppressed, "same low-confidence update should not be suppressed");
    require(lowSame->lowConfidenceUpdate, "same low-confidence update should be marked");
    requireNear(lowSame->aimPoint.x, 298.0f, 0.1f,
                "same low-confidence update should use the low-confidence aim point");

    auto lowDifferent = tracker.update(
        {makeDetection(295, 295, 50, 50, 0.20f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(lowDifferent.has_value(),
            "different low-confidence detection should not reset the current target");
    require(lowDifferent->lostHold,
            "different low-confidence detection should be ignored and treated as missing");
    require(!lowDifferent->suppressed,
            "different low-confidence detection should not suppress or steal");
}

void aimmyStickySameTargetUpdateWinsBeforeCenteredMismatch() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should acquire the sticky target");
    requireNear(first->aimPoint.x, 290.0f, 0.1f,
                "test setup should acquire around x=290");

    auto updated = tracker.update(
        {
            makeDetection(258, 284, 80, 80, 0.22f),
            makeDetection(295, 295, 50, 50, 0.95f),
        },
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(updated.has_value(), "same low-confidence target should produce an observation");
    require(updated->trackId == first->trackId,
            "same target update should keep the original sticky track id");
    require(!updated->suppressed,
            "same target update should win before centered mismatch suppression");
    require(updated->lowConfidenceUpdate,
            "low-confidence same target update should be marked");
    requireNear(updated->aimPoint.x, 298.0f, 0.1f,
                "same target update should use the low-confidence aim point");
    requireSingleTrackState(tracker, true, false,
                            "same target update should not switch away from the old track");
}

void trackedTargetsShowFreshActiveTargetAfterAcquire() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto observation = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(observation.has_value(), "first detection should acquire");
    const auto tracks = tracker.trackedTargets();
    require(tracks.size() == 1, "fresh acquire should expose one tracked target");
    require(tracks[0].active, "fresh acquire should mark the target active");
    require(!tracks[0].lost, "fresh acquire should not be lost");
    require(tracks[0].freshDetection, "fresh acquire should mark fresh detection");
}

void trackedTargetsShowActiveTargetDuringSuppression() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    require(tracker.update(
                {makeDetection(250, 280, 80, 80, 0.90f)},
                320.0f,
                320.0f,
                1.0f / 60.0f,
                options)
                .has_value(),
            "first detection should acquire");

    auto suppressed = tracker.update(
        {makeDetection(0, 280, 80, 80, 0.96f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(suppressed.has_value() && suppressed->suppressed,
            "mismatch should be suppressed before switch limit");
    requireSingleTrackState(tracker, true, false,
                            "suppression should expose the old active non-lost target");
    const auto tracks = tracker.trackedTargets();
    require(tracks[0].age == 2,
            "suppressed mismatch should age the active target instead of freezing it fresh");
}

void trackedTargetsShowLostActiveTargetDuringGhosting() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    require(tracker.update(
                {makeDetection(250, 280, 80, 80, 0.90f)},
                320.0f,
                320.0f,
                1.0f / 60.0f,
                options)
                .has_value(),
            "first detection should acquire");

    auto ghost = tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options);
    require(ghost.has_value() && ghost->lostHold, "missing target should ghost");
    requireSingleTrackState(tracker, true, true,
                            "ghosting should expose the old active lost target");
}

void trackedTargetsEmptyAfterGhostExpiry() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    require(tracker.update(
                {makeDetection(250, 280, 80, 80, 0.90f)},
                320.0f,
                320.0f,
                1.0f / 60.0f,
                options)
                .has_value(),
            "first detection should acquire");
    for (int i = 0; i < 3; ++i) {
        require(tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options).has_value(),
                "first three missing frames should ghost");
    }
    require(!tracker.update({}, 320.0f, 320.0f, 1.0f / 60.0f, options).has_value(),
            "fourth missing frame should expire ghost");
    require(tracker.trackedTargets().empty(), "reset/expiry should expose no tracked targets");
}

void suppressedMismatchDoesNotResetAimbotControllerState() {
    TargetObservationHandlingInput input;
    input.hasObservation = true;
    input.suppressed = true;
    input.hadCurrentTarget = true;
    input.hadActiveTrack = true;
    input.previousTrackingState = KalmanTracker::TrackingState::TRACKING;

    const auto decision = DecideTargetObservationHandling(input);
    require(!decision.publishTarget, "suppressed mismatch should publish no public target");
    require(!decision.resetFilters, "suppressed mismatch should not reset aim filters");
    require(!decision.resetControl, "suppressed mismatch should not reset control state");
    require(!decision.clearActiveTrack, "suppressed mismatch should preserve active track state");
    require(decision.trackingState == KalmanTracker::TrackingState::TRACKING,
            "suppressed mismatch should keep the controller in TRACKING state");
}

void controlDeadzoneSuppressesMoveInsideRadius() {
    const Detection det = makeDetection(250, 280, 80, 80, 0.90f);
    const float radius = computeControlDeadzoneRadiusPx(det, 25.0f);

    requireNear(radius, 20.0f, 0.001f, "25% of an 80px target box should be a 20px deadzone");
    require(isInsideControlDeadzone(12.0f, 5.0f, radius),
            "control output should be suppressed while crosshair error is inside deadzone");
}

void controlDeadzoneAllowsMoveOutsideRadius() {
    const Detection det = makeDetection(250, 280, 80, 80, 0.90f);
    const float radius = computeControlDeadzoneRadiusPx(det, 25.0f);

    require(!isInsideControlDeadzone(21.0f, 0.0f, radius),
            "control output should continue when crosshair error is outside deadzone");
}

void controlDeadzoneClampsPercentToBoxWidth() {
    const Detection det = makeDetection(250, 280, 80, 80, 0.90f);

    requireNear(computeControlDeadzoneRadiusPx(det, -10.0f), 0.0f, 0.001f,
                "negative control deadzone percent should clamp to zero");
    requireNear(computeControlDeadzoneRadiusPx(det, 150.0f), 80.0f, 0.001f,
                "control deadzone percent should clamp to one target box width");
}

void detectionDebugFormatterIncludesLocalScreenAimAndFilterState() {
    const Detection det = makeDetection(10, 20, 30, 40, 0.876f, 1);
    const std::string text = DebugLog::formatDetection(
        2,
        det,
        100.0f,
        100.0f,
        0.25f,
        5,
        7,
        0.50f,
        1);

    require(text.find("d2{pass=1") != std::string::npos,
            "detection debug should include pass state");
    require(text.find("cls=1") != std::string::npos,
            "detection debug should include class id");
    require(text.find("conf=0.88") != std::string::npos,
            "detection debug should include rounded confidence");
    require(text.find("box=(10,20,30,40)") != std::string::npos,
            "detection debug should include local box");
    require(text.find("screen=(15,27,30,40)") != std::string::npos,
            "detection debug should include screen box");
    require(text.find("aim=(25.0,30.0)") != std::string::npos,
            "detection debug should include local aim point");
    require(text.find("screenAim=(30.0,37.0)") != std::string::npos,
            "detection debug should include screen aim point");
    require(text.find("err=(-75.0,-70.0)") != std::string::npos,
            "detection debug should include aim error from center");
}

void oneEuroFilterSmoothsAbruptJumpButCanReset() {
    OneEuroPointFilter filter;
    filter.setParams(1.0f, 0.0f, 1.0f);

    const auto first = filter.filter({0.0f, 0.0f}, 1.0f / 60.0f);
    requireNear(first.first, 0.0f, 0.001f, "first One Euro sample should pass through");

    const auto jumped = filter.filter({100.0f, 0.0f}, 1.0f / 60.0f);
    require(jumped.first > 0.0f && jumped.first < 100.0f,
            "One Euro filter should smooth an abrupt jump");

    filter.reset();
    const auto resetSample = filter.filter({42.0f, 7.0f}, 1.0f / 60.0f);
    requireNear(resetSample.first, 42.0f, 0.001f, "reset One Euro sample x should pass through");
    requireNear(resetSample.second, 7.0f, 0.001f, "reset One Euro sample y should pass through");
}

void motionStepperSumMatchesDesiredMove() {
    MotionStepper stepper;
    MotionStepperConfig config;
    config.steps = 8;
    config.bezierEnabled = true;

    stepper.replan({80.0f, 0.0f}, config);

    MotionVec2 sum{};
    for (int i = 0; i < 8; ++i) {
        auto step = stepper.next();
        sum.x += step.x;
        sum.y += step.y;
    }

    requireNear(sum.x, 80.0f, 0.5f, "step sum should match desired x");
    requireNear(sum.y, 0.0f, 0.5f, "step sum should match desired y");
}

void smoothnessZeroOutputsClampedPidImmediatelyWithoutMotionLimiting() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.pidKp = 1.0f;
    config.pidKi = 0.0f;
    config.pidKd = 0.0f;
    config.pidMaxIntegral = 50.0f;
    config.pidMaxOutput = 100.0f;
    config.aimSmoothness = 0;
    config.bezierEnabled = true;

    const ControlTargetSnapshot snapshot = makeActiveControlSnapshot(520.0f, 320.0f, 1);

    auto output = engine.update(snapshot, config, 0.002f);

    requireNear(output.pidDx, 100.0f, 0.001f,
                "PID desired x should be clamped only by pid max output");
    requireNear(output.dx, 100.0f, 0.001f,
                "smoothness 0 should output the full PID x move immediately");
    requireNear(output.dy, 0.0f, 0.001f,
                "smoothness 0 should output the full PID y move immediately");
    require(output.quantizedX == 100 && output.quantizedY == 0,
            "smoothness 0 should quantize the immediate PID move");
    require(output.shouldOutput,
            "smoothness 0 should emit a mouse move on the same 2ms tick");
}

void controlEngineDeadzoneSuppressesOutput() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.deadzoneRadiusPx = 20.0f;

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 330.0f;
    snapshot.targetY = 320.0f;

    auto output = engine.update(snapshot, config, 0.002f);

    require(output.quantizedX == 0 && output.quantizedY == 0,
            "deadzone should suppress output");
}

void defaultControlPathIgnoresLegacyMotionGlobalConfig() {
    GlobalConfig baseGlobal;
    baseGlobal.pid_kp = 1.0f;
    baseGlobal.pid_ki = 0.0f;
    baseGlobal.pid_kd = 0.0f;
    baseGlobal.pid_max_output = 100.0f;
    baseGlobal.aim_smoothness = 1;
    baseGlobal.bezier_enabled = false;

    GlobalConfig legacyGlobal = baseGlobal;
    legacyGlobal.motion_advanced_override_enabled = true;
    legacyGlobal.motion_max_step_px = 2.0f;
    legacyGlobal.motion_near_max_step_px = 1.0f;
    legacyGlobal.motion_near_radius_px = 1000.0f;
    legacyGlobal.motion_max_speed_px_s = 10.0f;
    legacyGlobal.motion_max_accel_px_s2 = 10.0f;
    legacyGlobal.motion_steps = 80;

    const ControlTargetSnapshot snapshot = makeActiveControlSnapshot(400.0f, 320.0f, 1);

    AimbotControlEngine baseEngine;
    const auto base = baseEngine.update(
        snapshot,
        AimbotControlEngineConfigFromGlobal(baseGlobal),
        0.002f);

    AimbotControlEngine legacyEngine;
    const auto legacy = legacyEngine.update(
        snapshot,
        AimbotControlEngineConfigFromGlobal(legacyGlobal),
        0.002f);

    requireNear(base.dx, 80.0f, 0.001f,
                "base default path should output the full first path delta");
    requireNear(legacy.dx, base.dx, 0.001f,
                "legacy motion config should not affect the default first-principles path");
    require(legacy.quantizedX == base.quantizedX,
            "legacy motion config should not affect quantized output");
}

void smoothnessOneProducesMuchLargerFirstPathDeltaThanHundred() {
    GlobalConfig fastGlobal;
    fastGlobal.aim_smoothness = 1;
    fastGlobal.pid_kp = 1.0f;
    fastGlobal.pid_ki = 0.0f;
    fastGlobal.pid_kd = 0.0f;
    fastGlobal.pid_max_output = 100.0f;
    fastGlobal.bezier_enabled = false;

    GlobalConfig smoothGlobal = fastGlobal;
    smoothGlobal.aim_smoothness = 100;

    const ControlTargetSnapshot snapshot = makeActiveControlSnapshot(420.0f, 320.0f, 1);

    AimbotControlEngine fastEngine;
    const auto fast = fastEngine.update(
        snapshot,
        AimbotControlEngineConfigFromGlobal(fastGlobal),
        0.002f);

    AimbotControlEngine smoothEngine;
    const auto smooth = smoothEngine.update(
        snapshot,
        AimbotControlEngineConfigFromGlobal(smoothGlobal),
        0.002f);

    requireNear(fast.pidDx, 100.0f, 0.001f,
                "smoothness 1 should still start from the same PID desired move");
    requireNear(smooth.pidDx, 100.0f, 0.001f,
                "smoothness 100 should still start from the same PID desired move");
    requireNear(fast.dx, 100.0f, 0.001f,
                "smoothness 1 should emit the full one-step path delta");
    require(smooth.dx > 0.0f && smooth.dx < 6.0f,
            "smoothness 100 should split the path into many small deltas");
    require(MotionLength({fast.dx, fast.dy}) > MotionLength({smooth.dx, smooth.dy}) * 15.0f,
            "smoothness 1 should produce a much larger first path delta than smoothness 100");
}

void highSmoothnessDoesNotCreateLargeEffectiveDeadzone() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.pidKp = 0.71f;
    config.pidKi = 0.0f;
    config.pidKd = 0.0f;
    config.pidMaxIntegral = 50.0f;
    config.pidMaxOutput = 100.0f;
    config.deadzoneRadiusPx = 0.0f;
    config.aimSmoothness = 84;
    config.bezierEnabled = true;
    config.bezierCurveStrength = 0.11f;

    ControlTargetSnapshot snapshot = makeActiveControlSnapshot(330.0f, 320.0f, 100);

    bool emitted = false;
    for (int i = 0; i < 3; ++i) {
        const auto output = engine.update(snapshot, config, 0.002f);
        require(output.computed, "control should compute while aiming is active");
        require(!output.insideDeadzone, "zero configured deadzone must not suppress output");
        emitted = emitted || output.shouldOutput;
    }

    require(emitted,
            "high smoothness should not swallow a real 10px error for several 2ms ticks");
}

void sameTargetVersionConsumesPlannedPathOnlyOnceUntilNewVersion() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.aimSmoothness = 1;
    config.pidKp = 2.0f;
    config.pidKi = 0.0f;
    config.pidKd = 0.0f;
    config.pidMaxIntegral = 50.0f;
    config.pidMaxOutput = 80.0f;
    config.bezierEnabled = false;

    ControlTargetSnapshot snapshot = makeActiveControlSnapshot(370.0f, 320.0f, 42);
    const auto first = engine.update(snapshot, config, 0.002f);
    const auto repeated = engine.update(snapshot, config, 0.002f);

    snapshot.targetVersion = 43;
    const auto newVersion = engine.update(snapshot, config, 0.002f);

    requireNear(first.pidDx, 80.0f, 0.001f,
                "first target version should compute the clamped PID desired move");
    requireNear(first.dx, 80.0f, 0.001f,
                "first target version should output the one-step planned path");
    requireNear(repeated.pidDx, 80.0f, 0.001f,
                "repeated target version still computes the same PID desired move");
    requireNear(repeated.dx, 0.0f, 0.001f,
                "repeated target version should not replan and output the full PID move again");
    require(!repeated.shouldOutput,
            "repeated target version should have no quantized output after the path is consumed");
    requireNear(newVersion.dx, 80.0f, 0.001f,
                "new target version should allow replanning the PID move");
    require(newVersion.shouldOutput,
            "new target version should emit the replanned move");
}

void globalControlConfigMapsFirstPrinciplesFields() {
    GlobalConfig global;
    global.pid_kp = 1.25f;
    global.pid_ki = 0.02f;
    global.pid_kd = 0.03f;
    global.pid_max_integral = 44.0f;
    global.pid_max_output = 88.0f;
    global.bezier_enabled = false;
    global.bezier_curve_strength = 0.40f;
    global.aim_smoothness = 0;
    global.lock_start_max_error_px = 123.0f;

    const auto mapped = AimbotControlEngineConfigFromGlobal(global);
    requireNear(mapped.pidKp, 1.25f, 0.001f,
                "PID Kp should map into control engine config");
    requireNear(mapped.pidKi, 0.02f, 0.001f,
                "PID Ki should map into control engine config");
    requireNear(mapped.pidKd, 0.03f, 0.001f,
                "PID Kd should map into control engine config");
    requireNear(mapped.pidMaxIntegral, 44.0f, 0.001f,
                "PID max integral should map into control engine config");
    requireNear(mapped.pidMaxOutput, 88.0f, 0.001f,
                "PID max output should map into control engine config");
    require(!mapped.bezierEnabled,
            "Bezier enable flag should map into control engine config");
    requireNear(mapped.bezierCurveStrength, 0.40f, 0.001f,
                "Bezier curve strength should map into control engine config");
    require(mapped.aimSmoothness == 0,
            "smoothness 0 should map into control engine config");
    requireNear(mapped.lockStartMaxErrorPx, 123.0f, 0.001f,
                "lock start max error should map into control engine config");
}

void overlayDetectionStyleUsesDiWoClassColors() {
    requireColor(overlayDetectionBoxColor(0), OverlayRgbaColor{255, 255, 0, 255},
                 "class 0 (di/enemy) should render yellow");
    requireColor(overlayDetectionBoxColor(1), OverlayRgbaColor{128, 128, 128, 255},
                 "class 1 (wo/friendly) should render gray");
    requireColor(overlayDetectionBoxColor(99), OverlayRgbaColor{0, 255, 0, 255},
                 "unknown classes should keep the fallback green color");

    require(overlayDetectionBoxThickness(true) > overlayDetectionBoxThickness(false),
            "closest target highlight should use thickness instead of changing team color");
    requireNear(overlayDetectionAimPointRadius(true), 5.0f, 0.001f,
                "closest target aim marker should stay visually highlighted");
    requireNear(overlayDetectionAimPointRadius(false), 3.0f, 0.001f,
                "non-closest target aim marker should use the normal radius");
}

} // namespace

int main() {
    try {
        aimmyStickyAcquiresClosestTargetIgnoringConfidenceAndArea();
        aimmyStickyKeepsSameTargetWithinSizeScaledRadius();
        aimmyStickySuppressesDifferentTargetUntilMismatchLimit();
        aimmyStickySwitchesImmediatelyToVeryCenteredTarget();
        aimmyStickySwitchesAfterThreeMismatches();
        aimmyStickyGhostsMissingTargetForThreeFramesWithVelocity();
        aimmyStickyReappearanceAfterGhostUsesPredictedAimForVelocity();
        aimmyStickyReacquiresWithoutReleaseAfterGhostExpires();
        lowConfidenceSameTargetCanUpdateButCannotStealOrSuppress();
        aimmyStickySameTargetUpdateWinsBeforeCenteredMismatch();
        trackedTargetsShowFreshActiveTargetAfterAcquire();
        trackedTargetsShowActiveTargetDuringSuppression();
        trackedTargetsShowLostActiveTargetDuringGhosting();
        trackedTargetsEmptyAfterGhostExpiry();
        suppressedMismatchDoesNotResetAimbotControllerState();
        controlDeadzoneSuppressesMoveInsideRadius();
        controlDeadzoneAllowsMoveOutsideRadius();
        controlDeadzoneClampsPercentToBoxWidth();
        detectionDebugFormatterIncludesLocalScreenAimAndFilterState();
        oneEuroFilterSmoothsAbruptJumpButCanReset();
        motionStepperSumMatchesDesiredMove();
        smoothnessZeroOutputsClampedPidImmediatelyWithoutMotionLimiting();
        controlEngineDeadzoneSuppressesOutput();
        defaultControlPathIgnoresLegacyMotionGlobalConfig();
        smoothnessOneProducesMuchLargerFirstPathDeltaThanHundred();
        highSmoothnessDoesNotCreateLargeEffectiveDeadzone();
        sameTargetVersionConsumesPlannedPathOnlyOnceUntilNewVersion();
        globalControlConfigMapsFirstPrinciplesFields();
        overlayDetectionStyleUsesDiWoClassColors();
    } catch (const std::exception& e) {
        std::cerr << "ControlAlgorithmTests failed: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "ControlAlgorithmTests passed" << std::endl;
    return 0;
}
