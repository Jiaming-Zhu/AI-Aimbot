#include "BezierMotionPlanner.h"
#include "ControlDeadzone.h"
#include "AimbotControlEngine.h"
#include "DebugLogFormatter.h"
#include "MotionLimiter.h"
#include "MotionStepper.h"
#include "MotionTuning.h"
#include "OneEuroFilter.h"
#include "RobustTargetTracker.h"

#include <cmath>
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

int trackIdNearAimX(const std::vector<TrackedTarget>& tracks, float x) {
    int bestId = -1;
    float bestDistance = 1e9f;
    for (const auto& track : tracks) {
        if (track.lost) continue;
        const float distance = std::fabs(track.aimPoint.x - x);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestId = track.trackId;
        }
    }
    return bestDistance <= 20.0f ? bestId : -1;
}

void multiTargetTrackerKeepsIdsWhenDetectionOrderChanges() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    tracker.update(
        {
            makeDetection(80, 280, 80, 80, 0.90f),
            makeDetection(430, 280, 80, 80, 0.88f),
        },
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    const int leftId = trackIdNearAimX(tracker.trackedTargets(), 120.0f);
    const int rightId = trackIdNearAimX(tracker.trackedTargets(), 470.0f);
    require(leftId > 0, "left target should receive a track id");
    require(rightId > 0, "right target should receive a track id");
    require(leftId != rightId, "different targets should receive different track ids");

    tracker.update(
        {
            makeDetection(434, 280, 80, 80, 0.91f),
            makeDetection(84, 280, 80, 80, 0.86f),
        },
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(trackIdNearAimX(tracker.trackedTargets(), 124.0f) == leftId,
            "left target should keep the same track id when detection order changes");
    require(trackIdNearAimX(tracker.trackedTargets(), 474.0f) == rightId,
            "right target should keep the same track id when detection order changes");
}

void keepsLockedTargetAgainstSmallDistractorAdvantage() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    const float centerX = 320.0f;
    const float centerY = 320.0f;

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        centerX,
        centerY,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a track");
    const int lockedId = first->trackId;

    auto second = tracker.update(
        {
            makeDetection(252, 280, 80, 80, 0.86f),
            makeDetection(286, 280, 80, 80, 0.95f),
        },
        centerX,
        centerY,
        1.0f / 60.0f,
        options);

    require(second.has_value(), "tracker should keep an observation with detections present");
    require(second->trackId == lockedId, "active target should keep lock against a small distractor advantage");
    requireNear(second->aimPoint.x, 292.0f, 0.1f, "locked target aim point should follow the original target");
}

void lowConfidenceDetectionUpdatesOnlyAnExistingTrack() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto lowOnly = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.20f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(!lowOnly.has_value(), "low-confidence detection should not create a new track");

    auto high = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(high.has_value(), "high-confidence detection should create a track");

    auto lowMatched = tracker.update(
        {makeDetection(258, 284, 80, 80, 0.22f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(lowMatched.has_value(), "low-confidence detection should update an existing matched track");
    require(lowMatched->lowConfidenceUpdate, "matched update should be marked as low confidence");
    requireNear(lowMatched->aimPoint.x, 298.0f, 0.1f, "low-confidence matched aim point should be used");
}

void lostTargetIsHeldBrieflyThenDropped() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto high = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(high.has_value(), "high-confidence detection should create a track");

    auto held = tracker.update({}, 320.0f, 320.0f, 0.04f, options);
    require(held.has_value(), "recently lost target should be held briefly");
    require(held->lostHold, "held observation should be marked as lost hold");

    auto dropped = tracker.update({}, 320.0f, 320.0f, 0.05f, options);
    require(!dropped.has_value(), "target should drop after max lost time");
}

void lostLockedTargetDoesNotImmediatelySwitchToDistractor() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto high = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(high.has_value(), "high-confidence detection should create a track");
    const int lockedId = high->trackId;

    auto held = tracker.update(
        {makeDetection(50, 280, 80, 80, 0.95f)},
        320.0f,
        320.0f,
        0.04f,
        options);

    require(held.has_value(), "lost locked target should still produce a held observation");
    require(held->trackId == lockedId, "lost locked target should not switch to a distant distractor");
    require(held->lostHold, "lost locked target should be marked as lost hold while waiting for reacquire");
    requireNear(held->aimPoint.x, 290.0f, 0.1f, "held aim point should remain on the original target");
}

void closeUntrackedDistractorDoesNotStealLockedTrackId() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a locked track");
    const int lockedId = first->trackId;

    auto held = tracker.update(
        {makeDetection(320, 280, 80, 80, 0.95f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(held.has_value(), "close untracked distractor should not steal a brief locked target hold");
    require(held->trackId == lockedId, "close untracked distractor should not reuse the locked track id");
    require(held->lostHold, "close untracked distractor should leave the locked target in lost hold");
    requireNear(held->aimPoint.x, 290.0f, 0.1f, "held aim point should stay on the locked target");
}

void lockedTargetKeepsIdAcrossModerateBoxJitter() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a locked track");
    const int lockedId = first->trackId;

    auto jittered = tracker.update(
        {makeDetection(310, 280, 80, 80, 0.91f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(jittered.has_value(), "moderate one-frame box jitter should still produce an observation");
    require(jittered->trackId == lockedId, "moderate one-frame box jitter should keep the locked target id");
    require(!jittered->lostHold, "moderate one-frame box jitter should update the active track, not enter lost hold");
    requireNear(jittered->aimPoint.x, 350.0f, 0.1f, "active target aim point should follow the jittered box");
    require(tracker.trackedTargets().size() == 1, "moderate one-frame box jitter should not create a duplicate track id");
}

void trackedTargetsMarkOnlyTheActiveTrack() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto observation = tracker.update(
        {
            makeDetection(250, 280, 80, 80, 0.90f),
            makeDetection(430, 280, 80, 80, 0.88f),
        },
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(observation.has_value(), "tracker should select an active target");

    int activeCount = 0;
    int activeTrackId = -1;
    for (const auto& track : tracker.trackedTargets()) {
        if (!track.active) continue;
        ++activeCount;
        activeTrackId = track.trackId;
    }

    require(activeCount == 1, "tracked target snapshot should mark exactly one active track");
    require(activeTrackId == observation->trackId, "active track marker should match the current observation");
}

void trackerAimPointFollowsSmallDetectionJitter() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should create a track");
    requireNear(first->aimPoint.x, 290.0f, 0.1f, "new track should initialize aim point to raw detection x");
    requireNear(first->aimPoint.y, 320.0f, 0.1f, "new track should initialize aim point to raw detection y");

    auto jittered = tracker.update(
        {makeDetection(258, 284, 80, 80, 0.91f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(jittered.has_value(), "jittered detection should keep tracking");
    require(jittered->trackId == first->trackId, "jittered detection should keep the same track id");
    requireNear(jittered->aimPoint.x, 298.0f, 0.1f, "tracker aim point should follow raw detection x");
    requireNear(jittered->aimPoint.y, 324.0f, 0.1f, "tracker aim point should follow raw detection y");
}

void trackerAimPointFollowsMovedDetection() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first detection should create a track");

    auto moved = tracker.update(
        {makeDetection(290, 280, 80, 80, 0.91f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);

    require(moved.has_value(), "moved detection should keep tracking");
    requireNear(moved->aimPoint.x, 330.0f, 0.1f, "tracker aim point should follow moved raw detection x");
    requireNear(moved->aimPoint.y, 320.0f, 0.1f, "tracker aim point should follow moved raw detection y");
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

void lockoutDoesNotMutateTracksBeforeRelease() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a locked track");

    auto timedOut = tracker.update({}, 320.0f, 320.0f, 0.12f, options);
    require(!timedOut.has_value(), "missing locked target should time out");
    const size_t trackCountAfterTimeout = tracker.trackedTargets().size();

    auto lockedOut = tracker.update(
        {makeDetection(50, 280, 80, 80, 0.98f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(!lockedOut.has_value(), "lockout should suppress new target acquisition");
    require(tracker.trackedTargets().size() == trackCountAfterTimeout,
            "lockout should not create new tracks before release");
}

void lockedTargetRequiresReleaseBeforeReacquiringAfterTimeout() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a locked track");

    auto timedOut = tracker.update(
        {makeDetection(50, 280, 80, 80, 0.98f)},
        320.0f,
        320.0f,
        0.12f,
        options);
    require(!timedOut.has_value(), "locked target timeout should not immediately acquire a distractor");

    auto stillLockedOut = tracker.update(
        {makeDetection(52, 280, 80, 80, 0.98f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(!stillLockedOut.has_value(), "same press should not reacquire a new target after timeout");

    tracker.reset();
    auto afterRelease = tracker.update(
        {makeDetection(52, 280, 80, 80, 0.98f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(afterRelease.has_value(), "reset/release should allow acquiring a new target");
}

void timedOutLockedTargetRequiresReleaseEvenIfOriginalTargetReappears() {
    RobustTargetTracker tracker;
    TargetTrackerOptions options = defaultTrackerOptions();

    auto first = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.90f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(first.has_value(), "first high-confidence detection should create a locked track");

    auto timedOut = tracker.update({}, 320.0f, 320.0f, 0.12f, options);
    require(!timedOut.has_value(), "missing locked target should time out");

    auto originalReappeared = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.92f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(!originalReappeared.has_value(),
            "timed-out locked target should not reacquire until reset even if it reappears");

    tracker.reset();
    auto afterRelease = tracker.update(
        {makeDetection(250, 280, 80, 80, 0.92f)},
        320.0f,
        320.0f,
        1.0f / 60.0f,
        options);
    require(afterRelease.has_value(), "reset/release should allow reacquiring the original target");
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

void bezierPlannerReturnsIncrementalPartialSteps() {
    BezierMotionPlanner planner;
    BezierMotionConfig config;
    config.enabled = true;
    config.durationMs = 40.0f;
    config.curveStrength = 0.25f;
    config.replanThresholdPx = 8.0f;

    float totalX = 0.0f;
    float totalY = 0.0f;
    const auto first = planner.nextMove(40.0f, 0.0f, 0.010f, config);
    require(first.first > 0.0f && first.first < 40.0f,
            "Bezier planner should return a partial first step");
    totalX += first.first;
    totalY += first.second;

    for (int i = 0; i < 3; ++i) {
        const auto step = planner.nextMove(40.0f, 0.0f, 0.010f, config);
        totalX += step.first;
        totalY += step.second;
    }

    requireNear(totalX, 40.0f, 0.5f, "Bezier increments should sum to the requested x movement");
    requireNear(totalY, 0.0f, 0.5f, "Bezier increments should sum to the requested y movement");
}

void disabledBezierPlannerReturnsRawMove() {
    BezierMotionPlanner planner;
    BezierMotionConfig config;
    config.enabled = false;

    const auto step = planner.nextMove(12.0f, -5.0f, 0.010f, config);
    requireNear(step.first, 12.0f, 0.001f, "disabled Bezier x should be raw");
    requireNear(step.second, -5.0f, 0.001f, "disabled Bezier y should be raw");
}

void smoothnessMapsToExpectedMotionRange() {
    auto fast = MotionTuningFromSmoothness(10);
    auto normal = MotionTuningFromSmoothness(50);
    auto smooth = MotionTuningFromSmoothness(90);

    require(fast.limiter.maxStepPx > normal.limiter.maxStepPx,
            "lower smoothness should move faster");
    require(normal.limiter.maxStepPx > smooth.limiter.maxStepPx,
            "higher smoothness should use smaller steps");
    require(fast.motionSteps < smooth.motionSteps,
            "higher smoothness should use more path steps");
}

void motionLimiterClampsVectorLength() {
    MotionLimiter limiter;
    MotionLimiterConfig config;
    config.maxStepPx = 5.0f;
    config.maxSpeedPxS = 0.0f;
    config.maxAccelPxS2 = 0.0f;

    auto out = limiter.limit({30.0f, 40.0f}, config, 0.002f);

    requireNear(MotionLength(out), 5.0f, 0.001f,
                "vector length should be clamped to max step");
}

void motionLimiterUsesNearTargetStep() {
    MotionLimiter limiter;
    MotionLimiterConfig config;
    config.maxStepPx = 8.0f;
    config.nearMaxStepPx = 2.0f;
    config.nearRadiusPx = 40.0f;
    config.maxSpeedPxS = 0.0f;
    config.maxAccelPxS2 = 0.0f;

    auto out = limiter.limit({20.0f, 0.0f}, config, 0.002f);

    require(MotionLength(out) <= 2.01f, "near target should use smaller step");
}

void motionLimiterAppliesSpeedAndAccelerationLimits() {
    MotionLimiter limiter;
    MotionLimiterConfig config;
    config.maxStepPx = 100.0f;
    config.maxSpeedPxS = 1000.0f;
    config.maxAccelPxS2 = 10000.0f;

    auto first = limiter.limit({100.0f, 0.0f}, config, 0.002f);
    auto second = limiter.limit({100.0f, 0.0f}, config, 0.002f);

    require(MotionLength(first) <= 0.021f, "first step should respect acceleration");
    require(MotionLength(second) <= 0.061f, "second step should still respect acceleration");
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

void motionStepperBlendsSmallReplans() {
    MotionStepper stepper;
    MotionStepperConfig config;
    config.steps = 12;
    config.replanThresholdPx = 35.0f;
    config.replanBlend = 0.35f;

    stepper.replan({60.0f, 0.0f}, config);
    auto first = stepper.next();
    stepper.replan({64.0f, 2.0f}, config);
    auto second = stepper.next();

    require(MotionLength({second.x - first.x, second.y - first.y}) < 20.0f,
            "small replan should not jerk");
}

void controlEngineLimitsLargePidOutput() {
    AimbotControlEngine engine;
    AimbotControlEngineConfig config;
    config.pidKp = 0.67f;
    config.pidKi = 0.0f;
    config.pidKd = 0.0f;
    config.pidMaxIntegral = 50.0f;
    config.pidMaxOutput = 100.0f;
    config.bezierEnabled = true;
    config.motionMaxStepPx = 6.0f;
    config.motionMaxSpeedPxS = 0.0f;
    config.motionMaxAccelPxS2 = 0.0f;

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 520.0f;
    snapshot.targetY = 320.0f;

    auto output = engine.update(snapshot, config, 0.002f);

    require(MotionLength({output.dx, output.dy}) <= 6.01f,
            "control engine should limit large PID output");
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

void globalSmoothnessChangesControlEngineOutputWithoutAdvancedOverride() {
    GlobalConfig fastGlobal;
    fastGlobal.aim_smoothness = 10;
    fastGlobal.pid_kp = 0.67f;
    fastGlobal.pid_ki = 0.0f;
    fastGlobal.pid_kd = 0.0f;
    fastGlobal.pid_max_output = 100.0f;

    GlobalConfig smoothGlobal = fastGlobal;
    smoothGlobal.aim_smoothness = 90;

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 520.0f;
    snapshot.targetY = 320.0f;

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

    require(MotionLength({fast.dx, fast.dy}) > MotionLength({smooth.dx, smooth.dy}) * 1.5f,
            "lower smoothness should produce a larger first control step");
}

void globalMotionOverridesRequireAdvancedFlag() {
    GlobalConfig global;
    global.aim_smoothness = 90;
    global.motion_max_step_px = 12.0f;
    global.motion_near_max_step_px = 4.0f;
    global.motion_max_speed_px_s = 4000.0f;
    global.motion_max_accel_px_s2 = 50000.0f;
    global.motion_steps = 3;

    const auto defaultConfig = AimbotControlEngineConfigFromGlobal(global);
    require(defaultConfig.motionMaxStepPx == 0.0f,
            "motion max step should not override smoothness by default");
    require(defaultConfig.motionMaxSpeedPxS == 0.0f,
            "motion max speed should not override smoothness by default");
    require(defaultConfig.motionSteps == 0,
            "motion steps should not override smoothness by default");

    global.motion_advanced_override_enabled = true;
    const auto overrideConfig = AimbotControlEngineConfigFromGlobal(global);
    requireNear(overrideConfig.motionMaxStepPx, 12.0f, 0.001f,
                "advanced override should map max step");
    requireNear(overrideConfig.motionNearMaxStepPx, 4.0f, 0.001f,
                "advanced override should map near max step");
    requireNear(overrideConfig.motionMaxSpeedPxS, 4000.0f, 0.001f,
                "advanced override should map max speed");
    requireNear(overrideConfig.motionMaxAccelPxS2, 50000.0f, 0.001f,
                "advanced override should map max accel");
    require(overrideConfig.motionSteps == 3,
            "advanced override should map motion steps");
}

} // namespace

int main() {
    try {
        keepsLockedTargetAgainstSmallDistractorAdvantage();
        multiTargetTrackerKeepsIdsWhenDetectionOrderChanges();
        lowConfidenceDetectionUpdatesOnlyAnExistingTrack();
        lostTargetIsHeldBrieflyThenDropped();
        lostLockedTargetDoesNotImmediatelySwitchToDistractor();
        closeUntrackedDistractorDoesNotStealLockedTrackId();
        lockedTargetKeepsIdAcrossModerateBoxJitter();
        trackedTargetsMarkOnlyTheActiveTrack();
        trackerAimPointFollowsSmallDetectionJitter();
        trackerAimPointFollowsMovedDetection();
        controlDeadzoneSuppressesMoveInsideRadius();
        controlDeadzoneAllowsMoveOutsideRadius();
        controlDeadzoneClampsPercentToBoxWidth();
        detectionDebugFormatterIncludesLocalScreenAimAndFilterState();
        lockoutDoesNotMutateTracksBeforeRelease();
        lockedTargetRequiresReleaseBeforeReacquiringAfterTimeout();
        timedOutLockedTargetRequiresReleaseEvenIfOriginalTargetReappears();
        oneEuroFilterSmoothsAbruptJumpButCanReset();
        bezierPlannerReturnsIncrementalPartialSteps();
        disabledBezierPlannerReturnsRawMove();
        smoothnessMapsToExpectedMotionRange();
        motionLimiterClampsVectorLength();
        motionLimiterUsesNearTargetStep();
        motionLimiterAppliesSpeedAndAccelerationLimits();
        motionStepperSumMatchesDesiredMove();
        motionStepperBlendsSmallReplans();
        controlEngineLimitsLargePidOutput();
        controlEngineDeadzoneSuppressesOutput();
        globalSmoothnessChangesControlEngineOutputWithoutAdvancedOverride();
        globalMotionOverridesRequireAdvancedFlag();
    } catch (const std::exception& e) {
        std::cerr << "ControlAlgorithmTests failed: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "ControlAlgorithmTests passed" << std::endl;
    return 0;
}
