#include <iostream>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <optional>
#include <cstring>
#include <iomanip>
#include <limits>
#include <cstdint>
#include <sstream>

#include "ScreenGrabber.h"
#include "Detector.h"
#include "Overlay.h"
#include "Config.h"
#include "KalmanTracker.h"
#include "InputController.h"
#include "ConfigIO.h"
#include "RobustTargetTracker.h"
#include "TargetObservationHandling.h"
#include "ControlDeadzone.h"
#include "OneEuroFilter.h"
#include "ControlLoop.h"
#include "DebugLogFormatter.h"
#include "RuntimeArgs.h"
#include "RuntimeLogger.h"
#include "MouseOutput.h"

// Helper to set window input pass-through
static void SetInputPassThrough(HWND hwnd, bool enabled) {
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (enabled) {
        style |= WS_EX_TRANSPARENT;
        style |= WS_EX_LAYERED;
    } else {
        style &= ~WS_EX_TRANSPARENT;
    }
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, style);
}

static bool GetFileWriteTime(const std::string& path, FILETIME& outTime) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data)) {
        std::memset(&outTime, 0, sizeof(outTime));
        return false;
    }
    outTime = data.ftLastWriteTime;
    return true;
}

static bool FileTimeChanged(const FILETIME& a, const FILETIME& b) {
    return CompareFileTime(&a, &b) != 0;
}

static void LogMouseOutputConfig(RuntimeLogger& logger, const MouseOutputConfig& config) {
    if (config.backend == MouseOutputBackend::Makcu) {
        const std::string port = config.makcuPort.empty() ? "(empty)" : config.makcuPort;
        logger.info("Control output: MAKCU ASCII port=" + port +
                    " baud=" + std::to_string(config.makcuBaud) +
                    " segments=" + std::to_string(config.makcuMoveSegments) +
                    " fallback=" + std::string(config.makcuFallbackToWin32 ? "on" : "off"));
    } else {
        logger.info("Control output: Win32 mouse_event");
    }

    if (config.unsupportedProtocolRequested) {
        logger.warn("MAKCU V2 protocol is reserved/unsupported; using ASCII instead.");
    }
}

static void LogMouseOutputEvents(RuntimeLogger& logger, MouseOutputRouter& mouseOutput) {
    for (const auto& event : mouseOutput.drainEvents()) {
        logger.warn("Control output: " + event);
    }
}

static bool AutoFireCanPressLeft() {
    return Config.auto_fire_enabled &&
           Config.auto_fire_hotkey > 0 &&
           Config.auto_fire_hotkey != VK_LBUTTON;
}

static bool SetAutoFireButtonHeld(RuntimeLogger& logger,
                                  MouseOutputRouter& mouseOutput,
                                  bool& buttonHeld,
                                  bool shouldHold,
                                  std::chrono::steady_clock::time_point& lastFailureLogTime) {
    if (buttonHeld == shouldHold) {
        return true;
    }

    const bool ok = mouseOutput.setLeftButton(shouldHold);
    LogMouseOutputEvents(logger, mouseOutput);
    if (shouldHold) {
        buttonHeld = true;
    }
    if (!ok) {
        const auto now = std::chrono::steady_clock::now();
        if (lastFailureLogTime == std::chrono::steady_clock::time_point{} ||
            std::chrono::duration<float>(now - lastFailureLogTime).count() >= 1.0f) {
            logger.warn("Auto-fire left-button output failed: " + mouseOutput.statusText());
            lastFailureLogTime = now;
        }
        return false;
    }

    if (!shouldHold) {
        buttonHeld = false;
    }
    return true;
}

static void ExecuteMakcuBackendTestMove(RuntimeLogger& logger,
                                        MouseOutputRouter& mouseOutput,
                                        const MouseOutputConfig& config,
                                        int dx,
                                        int dy) {
    if (config.backend != MouseOutputBackend::Makcu) {
        logger.warn("MAKCU backend test requested while control backend is not MAKCU.");
        return;
    }

    logger.info("MAKCU backend test move requested: dx=" + std::to_string(dx) +
                " dy=" + std::to_string(dy));
    mouseOutput.connectNow();
    LogMouseOutputEvents(logger, mouseOutput);
    const bool ok = mouseOutput.movePixelsMakcuOnly(dx, dy);
    LogMouseOutputEvents(logger, mouseOutput);
    logger.info("MAKCU backend test move result: " + std::string(ok ? "ok" : "failed"));
}

static const TrackedTarget* FindActiveTrack(const std::vector<TrackedTarget>& tracks) {
    for (const auto& track : tracks) {
        if (track.active) return &track;
    }
    return nullptr;
}

static int FindClosestDetectionIndex(
    const std::vector<Detection>& detections,
    float centerX,
    float centerY)
{
    int bestIndex = -1;
    float bestDistSq = std::numeric_limits<float>::max();
    for (size_t i = 0; i < detections.size(); ++i) {
        const Detection& det = detections[i];
        if (det.confidence < Config.conf_thres) continue;
        if (Config.target_class_filter >= 0 && det.class_id != Config.target_class_filter) continue;
        const cv::Point2f aim = det.getAimPoint(Config.aim_offset_y);
        const float dx = aim.x - centerX;
        const float dy = aim.y - centerY;
        const float distSq = dx * dx + dy * dy;
        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            bestIndex = static_cast<int>(i);
        }
    }
    return bestIndex;
}

static void LogTargetGeometry(
    const std::optional<std::pair<float, float>>& trackedTarget,
    const std::vector<Detection>& detections,
    const std::vector<TrackedTarget>& tracks,
    float centerX,
    float centerY,
    int offsetX,
    int offsetY)
{
    if (!trackedTarget) return;

    const float blueX = trackedTarget->first;
    const float blueY = trackedTarget->second;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    oss << "[GEOM] filter=" << NormalizeAimFilterMode(Config.aim_filter_mode)
        << " dets=" << detections.size()
        << " tracks=" << tracks.size()
        << " blueLocal=" << DebugLog::formatPoint(blueX, blueY)
        << " blueScreen=" << DebugLog::formatPoint(blueX + offsetX, blueY + offsetY);

    const TrackedTarget* active = FindActiveTrack(tracks);
    if (active) {
        const cv::Point2f activeAim = active->detection.getAimPoint(Config.aim_offset_y);
        const bool insideActiveBox = DebugLog::pointInsideRect(blueX, blueY, active->detection.box);
        oss << " activeId=" << active->trackId
            << " activeBoxLocal=" << DebugLog::formatRect(active->detection.box)
            << " activeBoxScreen=" << DebugLog::formatRect(DebugLog::offsetRect(active->detection.box, offsetX, offsetY))
            << " activeAimLocal=" << DebugLog::formatPoint(activeAim.x, activeAim.y)
            << " blueMinusActiveAim=" << DebugLog::formatPoint(blueX - activeAim.x, blueY - activeAim.y)
            << " insideActiveBox=" << (insideActiveBox ? 1 : 0)
            << " activeConf=" << active->detection.confidence
            << " activeCls=" << active->detection.class_id
            << " fresh=" << (active->freshDetection ? 1 : 0)
            << " lost=" << (active->lost ? 1 : 0)
            << " low=" << (active->lowConfidenceUpdate ? 1 : 0);
    } else {
        oss << " activeId=none";
    }

    const int closestIndex = FindClosestDetectionIndex(detections, centerX, centerY);
    if (closestIndex >= 0) {
        const Detection& closest = detections[static_cast<size_t>(closestIndex)];
        const cv::Point2f closestAim = closest.getAimPoint(Config.aim_offset_y);
        oss << " closestBoxLocal=" << DebugLog::formatRect(closest.box)
            << " closestAimLocal=" << DebugLog::formatPoint(closestAim.x, closestAim.y)
            << " blueMinusClosestAim=" << DebugLog::formatPoint(blueX - closestAim.x, blueY - closestAim.y)
            << " closestConf=" << closest.confidence
            << " closestCls=" << closest.class_id;
    } else {
        oss << " closestBox=none";
    }

    std::cout << oss.str() << std::endl;
}

struct TargetPipelineDebug {
    bool hasObservation = false;
    int trackId = -1;
    int filterMode = AIM_FILTER_OFF;
    bool switchedTrack = false;
    bool freshDetection = false;
    bool lowConfidenceUpdate = false;
    bool lostHold = false;
    bool suppressed = false;
    float updateDt = 0.0f;
    float filterDt = 0.0f;
    float deadzoneRadiusPx = 0.0f;
    cv::Point2f rawAim{};
    cv::Point2f outputAim{};
    size_t trackCount = 0;
};

struct ControlPipelineDebug {
    bool computed = false;
    bool insideDeadzone = false;
    float errorX = 0.0f;
    float errorY = 0.0f;
    float deadzoneRadiusPx = 0.0f;
    float pidDx = 0.0f;
    float pidDy = 0.0f;
    float outputDx = 0.0f;
    float outputDy = 0.0f;
    float limitedDx = 0.0f;
    float limitedDy = 0.0f;
    float motionDt = 0.0f;
    bool bezierEnabled = false;
    float residualBeforeX = 0.0f;
    float residualBeforeY = 0.0f;
    float residualAfterX = 0.0f;
    float residualAfterY = 0.0f;
    int quantizedX = 0;
    int quantizedY = 0;
    bool shouldOutput = false;
    bool outputOk = false;
};

struct FrameTimingDebug {
    bool enabled = false;
    float messageMs = 0.0f;
    float configMs = 0.0f;
    float captureMs = 0.0f;
    float detectMs = 0.0f;
    float syncMs = 0.0f;
    float inputMs = 0.0f;
    float trackMs = 0.0f;
    float controlMs = 0.0f;
    float outputMs = 0.0f;
    float coordsMs = 0.0f;
    float overlayUpdateMs = 0.0f;
    float overlayRenderMs = 0.0f;
};

static float ElapsedMs(
    const std::chrono::steady_clock::time_point& start,
    const std::chrono::steady_clock::time_point& end)
{
    return std::chrono::duration<float, std::milli>(end - start).count();
}

static std::chrono::steady_clock::time_point TimingStart(const FrameTimingDebug& timing) {
    return timing.enabled ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
}

static void AddTimingMs(
    const FrameTimingDebug& timing,
    float& bucket,
    const std::chrono::steady_clock::time_point& start)
{
    if (timing.enabled) {
        bucket += ElapsedMs(start, std::chrono::steady_clock::now());
    }
}

static void LogTimingFrame(
    std::uint64_t frameIndex,
    const FrameTimingDebug& timing,
    const ControlLoopStats& controlStats,
    float totalMs,
    float fps,
    bool captureOk,
    size_t detectionCount,
    bool aimingActive,
    bool outputOk)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3)
        << "[TIMING] frame=" << frameIndex
        << " total=" << totalMs
        << " msg=" << timing.messageMs
        << " config=" << timing.configMs
        << " capture=" << timing.captureMs
        << " detect=" << timing.detectMs
        << " sync=" << timing.syncMs
        << " input=" << timing.inputMs
        << " track=" << timing.trackMs
        << " control=" << timing.controlMs
        << " output=" << timing.outputMs
        << " coords=" << timing.coordsMs
        << " overlayUpdate=" << timing.overlayUpdateMs
        << " overlayRender=" << timing.overlayRenderMs
        << " controlTicks=" << controlStats.ticks
        << " controlOutputs=" << controlStats.outputs
        << " controlAvgTick=" << controlStats.avgTickMs
        << " effectiveTickMs=" << controlStats.effectiveTickMs
        << " outputAvgMs=" << controlStats.outputAvgMs
        << " outputP95Ms=" << controlStats.outputP95Ms
        << " outputOverruns=" << controlStats.outputOverruns
        << " lastMove=(" << controlStats.lastQuantizedX << "," << controlStats.lastQuantizedY << ")"
        << " fps=" << fps
        << " captureOk=" << (captureOk ? 1 : 0)
        << " dets=" << detectionCount
        << " aiming=" << (aimingActive ? 1 : 0)
        << " outputOk=" << (outputOk ? 1 : 0);
    std::cout << oss.str() << std::endl;
}

static const char* MouseBackendName(const MouseOutputConfig& config) {
    return config.backend == MouseOutputBackend::Makcu ? "makcu" : "win32";
}

static ControlPipelineDebug ControlDebugFromLoopStats(const ControlLoopStats& stats) {
    ControlPipelineDebug debug;
    const AimbotControlOutput& output = stats.lastControl;
    debug.computed = output.computed;
    debug.insideDeadzone = output.insideDeadzone;
    debug.errorX = output.errorX;
    debug.errorY = output.errorY;
    debug.deadzoneRadiusPx = output.deadzoneRadiusPx;
    debug.pidDx = output.pidDx;
    debug.pidDy = output.pidDy;
    debug.outputDx = output.dx;
    debug.outputDy = output.dy;
    debug.limitedDx = output.limitedDx;
    debug.limitedDy = output.limitedDy;
    debug.bezierEnabled = Config.bezier_enabled;
    debug.residualBeforeX = output.residualBeforeX;
    debug.residualBeforeY = output.residualBeforeY;
    debug.residualAfterX = output.residualAfterX;
    debug.residualAfterY = output.residualAfterY;
    debug.quantizedX = output.quantizedX;
    debug.quantizedY = output.quantizedY;
    debug.motionDt = stats.lastTickMs / 1000.0f;
    debug.shouldOutput = stats.lastShouldOutput;
    debug.outputOk = stats.lastOutputOk;
    return debug;
}

static void LogDetailedDebugFrame(
    std::uint64_t frameIndex,
    const std::vector<Detection>& detections,
    const std::vector<TrackedTarget>& tracks,
    const std::optional<std::pair<float, float>>& trackedTarget,
    const TargetPipelineDebug& targetDebug,
    const ControlPipelineDebug& controlDebug,
    float centerX,
    float centerY,
    int captureW,
    int captureH,
    int offsetX,
    int offsetY,
    float fps,
    bool hotkeyPressed,
    bool windowOk,
    bool aimingActive,
    const MouseOutputConfig& mouseConfig,
    const std::string& mouseStatus,
    const ControlLoopStats& controlStats)
{
    constexpr size_t maxLoggedDetections = 12;
    constexpr size_t maxLoggedTracks = 12;
    const size_t validCount = static_cast<size_t>(std::count_if(
        detections.begin(),
        detections.end(),
        [](const Detection& det) {
            return DebugLog::detectionPassesFilter(det, Config.conf_thres, Config.target_class_filter);
        }));

    std::ostringstream frame;
    frame << std::fixed << std::setprecision(1)
          << "[FRAME] id=" << frameIndex
          << " aiming=" << (aimingActive ? 1 : 0)
          << " hotkey=" << (hotkeyPressed ? 1 : 0)
          << " windowOk=" << (windowOk ? 1 : 0)
          << " aimbot=" << (Config.aimbot_enabled ? 1 : 0)
          << " fps=" << fps
          << " capture=" << captureW << "x" << captureH
          << " offset=(" << offsetX << "," << offsetY << ")"
          << " center=" << DebugLog::formatPoint(centerX, centerY)
          << " conf=" << Config.conf_thres
          << " iou=" << Config.iou_thres
          << " classFilter=" << Config.target_class_filter
          << " selection=" << Config.target_selection_mode;
    std::cout << frame.str() << std::endl;

    std::ostringstream dets;
    dets << "[DETS] frame=" << frameIndex
         << " count=" << detections.size()
         << " valid=" << validCount
         << " shown=" << std::min(detections.size(), maxLoggedDetections);
    for (size_t i = 0; i < detections.size() && i < maxLoggedDetections; ++i) {
        dets << " "
             << DebugLog::formatDetection(
                    static_cast<int>(i),
                    detections[i],
                    centerX,
                    centerY,
                    Config.aim_offset_y,
                    offsetX,
                    offsetY,
                    Config.conf_thres,
                    Config.target_class_filter);
    }
    if (detections.size() > maxLoggedDetections) {
        dets << " truncated=" << (detections.size() - maxLoggedDetections);
    }
    std::cout << dets.str() << std::endl;

    std::ostringstream trackLine;
    trackLine << "[TRACKS] frame=" << frameIndex
              << " count=" << tracks.size()
              << " shown=" << std::min(tracks.size(), maxLoggedTracks);
    for (size_t i = 0; i < tracks.size() && i < maxLoggedTracks; ++i) {
        trackLine << " "
                  << DebugLog::formatTrack(
                         static_cast<int>(i),
                         tracks[i],
                         Config.aim_offset_y,
                         offsetX,
                         offsetY);
    }
    if (tracks.size() > maxLoggedTracks) {
        trackLine << " truncated=" << (tracks.size() - maxLoggedTracks);
    }
    std::cout << trackLine.str() << std::endl;

    std::ostringstream pipe;
    pipe << std::fixed << std::setprecision(3)
         << "[PIPE] frame=" << frameIndex
         << " obs=" << (targetDebug.hasObservation ? 1 : 0)
         << " id=" << targetDebug.trackId
         << " switched=" << (targetDebug.switchedTrack ? 1 : 0)
         << " filter=" << DebugLog::filterModeName(targetDebug.filterMode)
         << "(" << targetDebug.filterMode << ")"
         << " dt=" << targetDebug.updateDt
         << " filterDt=" << targetDebug.filterDt
         << " fresh=" << (targetDebug.freshDetection ? 1 : 0)
         << " low=" << (targetDebug.lowConfidenceUpdate ? 1 : 0)
         << " lostHold=" << (targetDebug.lostHold ? 1 : 0)
         << " suppressed=" << (targetDebug.suppressed ? 1 : 0)
         << " rawAim=" << DebugLog::formatPoint(targetDebug.rawAim.x, targetDebug.rawAim.y)
         << " outputAim=" << DebugLog::formatPoint(targetDebug.outputAim.x, targetDebug.outputAim.y)
         << " blue=";
    if (trackedTarget) {
        pipe << DebugLog::formatPoint(trackedTarget->first, trackedTarget->second);
    } else {
        pipe << "none";
    }
    pipe << " deadzone=" << std::fixed << std::setprecision(1) << targetDebug.deadzoneRadiusPx
         << " trackCount=" << targetDebug.trackCount;
    std::cout << pipe.str() << std::endl;

    std::ostringstream ctrl;
    ctrl << std::fixed << std::setprecision(3)
         << "[CTRL] frame=" << frameIndex
         << " computed=" << (controlDebug.computed ? 1 : 0)
         << " err=" << DebugLog::formatPoint(controlDebug.errorX, controlDebug.errorY)
         << " deadzone=" << std::fixed << std::setprecision(1) << controlDebug.deadzoneRadiusPx
         << " insideDeadzone=" << (controlDebug.insideDeadzone ? 1 : 0)
         << " pid=" << DebugLog::formatPair(controlDebug.pidDx, controlDebug.pidDy)
         << " motion=" << DebugLog::formatPair(controlDebug.outputDx, controlDebug.outputDy)
         << " limited=" << DebugLog::formatPair(controlDebug.limitedDx, controlDebug.limitedDy)
         << " motionDt=" << std::fixed << std::setprecision(3) << controlDebug.motionDt
         << " bezier=" << (controlDebug.bezierEnabled ? 1 : 0)
         << " residualBefore=" << DebugLog::formatPair(controlDebug.residualBeforeX, controlDebug.residualBeforeY)
         << " quantized=(" << controlDebug.quantizedX << "," << controlDebug.quantizedY << ")"
         << " residualAfter=" << DebugLog::formatPair(controlDebug.residualAfterX, controlDebug.residualAfterY)
         << " shouldOutput=" << (controlDebug.shouldOutput ? 1 : 0)
         << " outputOk=" << (controlDebug.outputOk ? 1 : 0)
         << " controlLoop=" << (Config.control_loop_enabled ? 1 : 0)
         << " effectiveTickMs=" << controlStats.effectiveTickMs
         << " backend=" << MouseBackendName(mouseConfig)
         << " mouseStatus=\"" << mouseStatus << "\"";
    std::cout << ctrl.str() << std::endl;
}

// Aimbot controller structure
struct AimbotController {
    KalmanTracker tracker;
    RobustTargetTracker targetTracker;
    OneEuroPointFilter aimFilter;
    AimbotControlEngine singleLoopControlEngine;
    
    bool isAiming = false;
    std::optional<std::pair<float, float>> currentTarget;
    KalmanTracker::TrackingState trackingState = KalmanTracker::TrackingState::LOST;
    
    AimbotController()
        : tracker(Config.kalman_max_lost_time,
                  Config.kalman_reset_threshold,
                  Config.kalman_max_speed,
                  Config.kalman_process_noise,
                  Config.kalman_measurement_noise) {
        m_lastTargetUpdateTime = std::chrono::steady_clock::now();
        m_lastMotionTime = m_lastTargetUpdateTime;
    }
    
    // Update Kalman parameters
    void updateKalmanParams() {
        tracker.setMaxLostTime(Config.kalman_max_lost_time);
        tracker.setResetThreshold(Config.kalman_reset_threshold);
        tracker.setMaxSpeed(Config.kalman_max_speed);
        tracker.setParams(Config.kalman_process_noise, Config.kalman_measurement_noise);
    }
    
    // Reset state
    void reset() {
        tracker.reset();
        targetTracker.reset();
        aimFilter.reset();
        singleLoopControlEngine.reset();
        currentTarget = std::nullopt;
        trackingState = KalmanTracker::TrackingState::LOST;
        m_activeTrackId = -1;
        m_currentControlDeadzoneRadiusPx = 0.0f;
        m_lastAimFilterMode = NormalizeAimFilterMode(Config.aim_filter_mode);
        m_lastTargetUpdateTime = std::chrono::steady_clock::now();
        m_lastMotionTime = m_lastTargetUpdateTime;
        m_lastTargetDebug = {};
        m_lastControlDebug = {};
    }

    void resetSingleLoopControl() {
        singleLoopControlEngine.reset();
        m_lastMotionTime = std::chrono::steady_clock::now();
        m_lastControlDebug = {};
    }
    
    // Process detections, return tracked target position
    std::optional<std::pair<float, float>> processDetections(
        const std::vector<Detection>& detections,
        float centerX, float centerY
    ) {
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - m_lastTargetUpdateTime).count();
        if (dt <= 0.0f) dt = 0.001f;
        const float filterDt = std::min(dt, 0.1f);
        m_lastTargetUpdateTime = now;

        const int aimFilterMode = NormalizeAimFilterMode(Config.aim_filter_mode);
        m_lastTargetDebug = {};
        m_lastTargetDebug.updateDt = dt;
        m_lastTargetDebug.filterDt = filterDt;
        m_lastTargetDebug.filterMode = aimFilterMode;
        if (aimFilterMode != m_lastAimFilterMode) {
            tracker.reset();
            aimFilter.reset();
            singleLoopControlEngine.reset();
            m_lastAimFilterMode = aimFilterMode;
        }

        TargetTrackerOptions options;
        options.confThreshold = Config.conf_thres;
        options.lowConfThreshold = std::max(0.0f, std::min(Config.conf_thres, Config.tracker_low_conf_thres));
        options.classFilter = Config.target_class_filter;
        options.selectionMode = Config.target_selection_mode;
        options.aimOffsetY = Config.aim_offset_y;
        options.matchDistancePx = std::max(1.0f, Config.tracker_match_distance);
        options.maxLostTimeSec = std::max(0.0f, Config.tracker_max_lost_time);
        options.activeTrackBonus = std::max(0.0f, Config.tracker_active_bonus);
        options.switchMargin = std::max(0.0f, Config.tracker_switch_margin);
        options.strictLock = Config.tracker_strict_lock;
        options.requireReleaseToReacquire = Config.tracker_require_release_to_reacquire;

        auto observation = targetTracker.update(detections, centerX, centerY, dt, options);
        m_lastTargetDebug.trackCount = targetTracker.trackedTargets().size();
        TargetObservationHandlingInput handlingInput;
        handlingInput.hasObservation = observation.has_value();
        handlingInput.suppressed = observation && observation->suppressed;
        handlingInput.lostHold = observation && observation->lostHold;
        handlingInput.hadCurrentTarget = currentTarget.has_value();
        handlingInput.hadActiveTrack = m_activeTrackId >= 0;
        handlingInput.previousTrackingState = trackingState;
        const auto handling = DecideTargetObservationHandling(handlingInput);
        if (!observation) {
            currentTarget = std::nullopt;
            m_currentControlDeadzoneRadiusPx = 0.0f;
            trackingState = handling.trackingState;
            if (handling.resetFilters) {
                tracker.reset();
                aimFilter.reset();
            }
            if (handling.resetControl) {
                singleLoopControlEngine.reset();
                m_lastControlDebug = {};
            }
            if (handling.clearActiveTrack) {
                m_activeTrackId = -1;
            }
            return currentTarget;
        }

        if (observation->suppressed) {
            currentTarget = std::nullopt;
            m_lastTargetDebug.hasObservation = true;
            m_lastTargetDebug.trackId = observation->trackId;
            m_lastTargetDebug.switchedTrack = false;
            m_lastTargetDebug.freshDetection = observation->freshDetection;
            m_lastTargetDebug.lowConfidenceUpdate = observation->lowConfidenceUpdate;
            m_lastTargetDebug.lostHold = observation->lostHold;
            m_lastTargetDebug.suppressed = true;
            m_lastTargetDebug.deadzoneRadiusPx = m_currentControlDeadzoneRadiusPx;
            m_lastTargetDebug.rawAim = observation->aimPoint;
            m_lastTargetDebug.outputAim = observation->aimPoint;
            trackingState = handling.trackingState;
            return currentTarget;
        }

        const bool switchedTrack = observation->trackId != m_activeTrackId;
        if (observation->trackId != m_activeTrackId) {
            m_activeTrackId = observation->trackId;
            tracker.reset();
            aimFilter.reset();
            singleLoopControlEngine.reset();
        }

        m_currentControlDeadzoneRadiusPx =
            computeControlDeadzoneRadiusPx(observation->detection, Config.tracker_deadzone_percent);

        std::pair<float, float> point{observation->aimPoint.x, observation->aimPoint.y};
        m_lastTargetDebug.hasObservation = true;
        m_lastTargetDebug.trackId = observation->trackId;
        m_lastTargetDebug.switchedTrack = switchedTrack;
        m_lastTargetDebug.freshDetection = observation->freshDetection;
        m_lastTargetDebug.lowConfidenceUpdate = observation->lowConfidenceUpdate;
        m_lastTargetDebug.lostHold = observation->lostHold;
        m_lastTargetDebug.suppressed = observation->suppressed;
        m_lastTargetDebug.deadzoneRadiusPx = m_currentControlDeadzoneRadiusPx;
        m_lastTargetDebug.rawAim = observation->aimPoint;
        if (aimFilterMode == AIM_FILTER_ONE_EURO && observation->freshDetection) {
            aimFilter.setParams(
                Config.one_euro_min_cutoff,
                Config.one_euro_beta,
                Config.one_euro_d_cutoff);
            point = aimFilter.filter(point, filterDt);
        } else if (aimFilterMode == AIM_FILTER_KALMAN) {
            if (observation->freshDetection) {
                point = tracker.update(point.first, point.second, observation->detection.confidence);
            } else if (observation->lostHold) {
                auto predicted = tracker.predict();
                if (predicted) {
                    point = *predicted;
                }
            }
        }

        currentTarget = point;
        m_lastTargetDebug.outputAim = cv::Point2f(point.first, point.second);
        trackingState = handling.trackingState;
        return currentTarget;
    }
    
    // Calculate mouse movement for the single-loop output path used when the
    // high-frequency control thread is disabled.
    std::pair<int, int> computeMouseOutputMove(float targetX, float targetY, float centerX, float centerY) {
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - m_lastMotionTime).count();
        if (dt <= 0.0f) dt = 0.001f;
        if (dt > 0.1f) dt = 0.1f;
        m_lastMotionTime = now;

        ControlTargetSnapshot snapshot;
        snapshot.valid = true;
        snapshot.aimingActive = true;
        snapshot.hotkeyPressed = true;
        snapshot.windowOk = true;
        snapshot.targetX = targetX;
        snapshot.targetY = targetY;
        snapshot.centerX = centerX;
        snapshot.centerY = centerY;
        snapshot.deadzoneRadiusPx = m_currentControlDeadzoneRadiusPx;
        snapshot.trackId = m_activeTrackId;
        snapshot.targetVersion = 0;

        const auto output = singleLoopControlEngine.update(
            snapshot,
            AimbotControlEngineConfigFromGlobal(Config),
            dt);

        m_lastControlDebug = {};
        m_lastControlDebug.computed = output.computed;
        m_lastControlDebug.errorX = output.errorX;
        m_lastControlDebug.errorY = output.errorY;
        m_lastControlDebug.deadzoneRadiusPx = output.deadzoneRadiusPx;
        m_lastControlDebug.insideDeadzone = output.insideDeadzone;
        m_lastControlDebug.pidDx = output.pidDx;
        m_lastControlDebug.pidDy = output.pidDy;
        m_lastControlDebug.outputDx = output.dx;
        m_lastControlDebug.outputDy = output.dy;
        m_lastControlDebug.limitedDx = output.limitedDx;
        m_lastControlDebug.limitedDy = output.limitedDy;
        m_lastControlDebug.motionDt = dt;
        m_lastControlDebug.bezierEnabled = Config.bezier_enabled;
        m_lastControlDebug.residualBeforeX = output.residualBeforeX;
        m_lastControlDebug.residualBeforeY = output.residualBeforeY;
        m_lastControlDebug.quantizedX = output.quantizedX;
        m_lastControlDebug.quantizedY = output.quantizedY;
        m_lastControlDebug.residualAfterX = output.residualAfterX;
        m_lastControlDebug.residualAfterY = output.residualAfterY;
        m_lastControlDebug.shouldOutput = output.shouldOutput;

        return {output.quantizedX, output.quantizedY};
    }

    KalmanTracker::TrackingState getTrackingState() const {
        return trackingState;
    }

    std::vector<TrackedTarget> trackedTargets() const {
        return targetTracker.trackedTargets();
    }

    const TargetPipelineDebug& lastTargetDebug() const {
        return m_lastTargetDebug;
    }

    const ControlPipelineDebug& lastControlDebug() const {
        return m_lastControlDebug;
    }

    float currentControlDeadzoneRadiusPx() const {
        return m_currentControlDeadzoneRadiusPx;
    }

    int activeTrackId() const {
        return m_activeTrackId;
    }

    void setLastOutputOk(bool outputOk) {
        m_lastControlDebug.outputOk = outputOk;
    }

private:
    int m_activeTrackId = -1;
    int m_lastAimFilterMode = AIM_FILTER_ONE_EURO;
    float m_currentControlDeadzoneRadiusPx = 0.0f;
    TargetPipelineDebug m_lastTargetDebug;
    ControlPipelineDebug m_lastControlDebug;
    std::chrono::steady_clock::time_point m_lastTargetUpdateTime;
    std::chrono::steady_clock::time_point m_lastMotionTime;
};

int main(int argc, char** argv) {
    RuntimeArgs runtimeArgs = RuntimeArgs::Parse(argc, argv);
    RuntimeLogger runtimeLogger;
    if (!runtimeArgs.logFile.empty()) {
        runtimeLogger.open(runtimeArgs.logFile);
    }

    std::cout << "=============================================" << std::endl;
    std::cout << "  C++ AI Aimbot (Full Version)" << std::endl;
    std::cout << "=============================================" << std::endl;
    
    // Load saved config (if exists)
    const std::string configPath = runtimeArgs.configPath.empty()
        ? ConfigIO::DEFAULT_CONFIG_FILE
        : runtimeArgs.configPath;
    ConfigIO::Load(configPath);
    
    std::cout << "Hotkeys:" << std::endl;
    std::cout << "  [Mouse5]  : Hold to aim (default)" << std::endl;
    std::cout << "  [O]       : Toggle Aimbot On/Off" << std::endl;
    std::cout << "  [END]     : Exit" << std::endl;
    std::cout << "=============================================" << std::endl;

    MouseOutputRouter mouseOutput;
    MouseOutputConfig mouseOutputConfig = MouseOutputConfigFromGlobal(Config);
    mouseOutput.configure(mouseOutputConfig);
    LogMouseOutputConfig(runtimeLogger, mouseOutputConfig);
    if (mouseOutputConfig.backend == MouseOutputBackend::Makcu) {
        mouseOutput.connectNow();
        LogMouseOutputEvents(runtimeLogger, mouseOutput);
    }
    int lastMakcuTestNonce = Config.makcu_test_nonce;
    if (Config.makcu_test_nonce > 0) {
        ExecuteMakcuBackendTestMove(
            runtimeLogger,
            mouseOutput,
            mouseOutputConfig,
            Config.makcu_test_dx,
            Config.makcu_test_dy);
        Config.makcu_test_nonce = 0;
        ConfigIO::Save(configPath);
        lastMakcuTestNonce = 0;
    }

    ScreenGrabber grabber;
    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);

    // Initialize with center region capture (like Python version)
    if (!grabber.Initialize(screenW, screenH, Config.capture_width, Config.capture_height)) {
        std::cerr << "Failed to init grabber." << std::endl;
        return -1;
    }
    
    // Get actual capture dimensions
    const int captureW = grabber.GetCaptureWidth();
    const int captureH = grabber.GetCaptureHeight();

    std::string modelPath;
    if (!runtimeArgs.modelPath.empty()) {
        modelPath = runtimeArgs.modelPath;
    } else if (!Config.model_path.empty()) {
        modelPath = Config.model_path;
    } else {
        modelPath = "../../models/hpre_yolo11s_640_stage2_fp16.engine";
        if (GetFileAttributesA(modelPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
            modelPath = "../../models/yolo11s.engine";
        }
        if (GetFileAttributesA(modelPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
            modelPath = "models/hpre_yolo11s_640_stage2_fp16.engine";
        }
        if (GetFileAttributesA(modelPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
            modelPath = "models/yolo11s.engine";
        }
    }
    std::cout << "Model: " << modelPath << std::endl;
    runtimeLogger.info("Config: " + configPath);
    runtimeLogger.info("Model: " + modelPath);

    Detector detector(modelPath);
    if (!detector.Initialize()) {
        std::cerr << "Failed to init detector." << std::endl;
        return -1;
    }

    Overlay overlay;
    if (!overlay.Initialize(screenW, screenH)) {
        std::cerr << "Failed to init overlay." << std::endl;
        return -1;
    }

    // Initialize aimbot controller
    AimbotController aimbot;
    AimbotControlEngine controlEngine;
    ControlLoop controlLoop(&controlEngine, &mouseOutput);
    controlLoop.configure(ControlLoopConfigFromGlobal(Config));
    controlLoop.start();
    
    SetInputPassThrough(overlay.GetHwnd(), true);

    std::cout << "Initialization Complete." << std::endl;
    std::cout << "Capture region: " << captureW << "x" << captureH << " (center of screen)" << std::endl;

    // Center point is now relative to capture region (like Python version)
    // This ensures max error is only ±captureW/2 instead of ±screenW/2
    const float centerX = static_cast<float>(captureW) / 2.0f;
    const float centerY = static_cast<float>(captureH) / 2.0f;
    
    std::cout << "Aim center: (" << centerX << ", " << centerY << ")" << std::endl;

    // Performance monitoring
    auto lastPrintTime = std::chrono::steady_clock::now();
    int frameCount = 0;
    float fps = 0.0f;
    FILETIME lastConfigWriteTime{};
    GetFileWriteTime(configPath, lastConfigWriteTime);
    auto lastConfigPollTime = std::chrono::steady_clock::now();
    auto lastMouseOutputFailureLogTime = std::chrono::steady_clock::time_point{};
    auto lastAutoFireOutputFailureLogTime = std::chrono::steady_clock::time_point{};
    std::uint64_t frameIndex = 0;
    std::uint64_t lastPublishedTargetVersion = 0;
    int debugFrameCounter = 0;
    int timingFrameCounter = 0;
    bool singleLoopAutoFireButtonHeld = false;
    
    // Hotkey state tracking
    bool lastToggleAimbot = false;

    while (true) {
        ++frameIndex;
        auto frameStart = std::chrono::steady_clock::now();
        FrameTimingDebug timing;
        timing.enabled = Config.debug_timing_output;
        
        auto messageTimingStart = TimingStart(timing);
        MSG msg;
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) {
                controlLoop.stop();
                SetAutoFireButtonHeld(runtimeLogger, mouseOutput, singleLoopAutoFireButtonHeld, false,
                                      lastAutoFireOutputFailureLogTime);
                return 0;
            }
        }
        AddTimingMs(timing, timing.messageMs, messageTimingStart);

        // Exit detection
        if (GetAsyncKeyState(VK_END)) break;

        auto configTimingStart = TimingStart(timing);
        auto nowForConfig = std::chrono::steady_clock::now();
        if (std::chrono::duration<float>(nowForConfig - lastConfigPollTime).count() >= 0.5f) {
            FILETIME currentConfigWriteTime{};
            if (GetFileWriteTime(configPath, currentConfigWriteTime) &&
                FileTimeChanged(currentConfigWriteTime, lastConfigWriteTime)) {
                if (ConfigIO::Load(configPath)) {
                    lastConfigWriteTime = currentConfigWriteTime;
                    controlLoop.setAutoFireHotkeyPressed(false);
                    controlLoop.publishTarget(ControlTargetSnapshot{});
                    controlLoop.stop();
                    SetAutoFireButtonHeld(runtimeLogger, mouseOutput, singleLoopAutoFireButtonHeld, false,
                                          lastAutoFireOutputFailureLogTime);
                    mouseOutputConfig = MouseOutputConfigFromGlobal(Config);
                    mouseOutput.configure(mouseOutputConfig);
                    controlLoop.configure(ControlLoopConfigFromGlobal(Config));
                    controlLoop.start();
                    runtimeLogger.info("Runtime config reloaded.");
                    LogMouseOutputConfig(runtimeLogger, mouseOutputConfig);
                    if (mouseOutputConfig.backend == MouseOutputBackend::Makcu) {
                        mouseOutput.connectNow();
                        LogMouseOutputEvents(runtimeLogger, mouseOutput);
                    }
                    if (Config.makcu_test_nonce > 0 &&
                        Config.makcu_test_nonce != lastMakcuTestNonce) {
                        lastMakcuTestNonce = Config.makcu_test_nonce;
                        ExecuteMakcuBackendTestMove(
                            runtimeLogger,
                            mouseOutput,
                            mouseOutputConfig,
                            Config.makcu_test_dx,
                            Config.makcu_test_dy);
                        Config.makcu_test_nonce = 0;
                        ConfigIO::Save(configPath);
                        GetFileWriteTime(configPath, lastConfigWriteTime);
                        lastMakcuTestNonce = 0;
                    }
                }
            }
            lastConfigPollTime = nowForConfig;
        }
        AddTimingMs(timing, timing.configMs, configTimingStart);
        
        // Toggle Aimbot (O key)
        auto inputTimingStart = TimingStart(timing);
        const bool curToggleAimbot = InputController::isKeyPressed(Config.toggle_aimbot_key);
        if (curToggleAimbot && !lastToggleAimbot) {
            Config.aimbot_enabled = !Config.aimbot_enabled;
            std::cout << "Aimbot: " << (Config.aimbot_enabled ? "ON" : "OFF") << std::endl;
            if (!Config.aimbot_enabled) {
                aimbot.reset();
                controlLoop.publishTarget(ControlTargetSnapshot{});
                lastPublishedTargetVersion = 0;
            }
        }
        lastToggleAimbot = curToggleAimbot;
        AddTimingMs(timing, timing.inputMs, inputTimingStart);

        // Screen capture and detection
        std::vector<Detection> detections;
        bool captureOk = false;
        auto captureTimingStart = TimingStart(timing);
        captureOk = grabber.Capture();
        AddTimingMs(timing, timing.captureMs, captureTimingStart);
        if (captureOk) {
            const cv::Mat& frame = grabber.GetCpuFrame();
            auto detectTimingStart = TimingStart(timing);
            detections = detector.Detect(frame);
            AddTimingMs(timing, timing.detectMs, detectTimingStart);
        }

        // Sync parameters from Config to AimbotController (in case GUI changed them)
        auto syncTimingStart = TimingStart(timing);
        aimbot.updateKalmanParams();
        AddTimingMs(timing, timing.syncMs, syncTimingStart);

        // Aimbot logic
        bool aimingActive = false;
        bool hotkeyPressed = false;
        bool autoFireHotkeyPressed = false;
        bool windowOk = false;
        bool outputOk = false;
        std::optional<std::pair<float, float>> trackedTarget = std::nullopt;
        
        if (Config.aimbot_enabled) {
            // Check aimbot conditions
            inputTimingStart = TimingStart(timing);
            const bool aimHotkeyPressed = InputController::isKeyPressed(Config.aimbot_hotkey);
            autoFireHotkeyPressed = Config.auto_fire_enabled &&
                                    Config.auto_fire_hotkey > 0 &&
                                    InputController::isKeyPressed(Config.auto_fire_hotkey);
            hotkeyPressed = aimHotkeyPressed || autoFireHotkeyPressed;
            controlLoop.setAutoFireHotkeyPressed(autoFireHotkeyPressed);
            windowOk = !Config.require_foreground || 
                       (GetForegroundWindow() != overlay.GetHwnd());
            AddTimingMs(timing, timing.inputMs, inputTimingStart);
            
            if (hotkeyPressed && windowOk) {
                if (!aimbot.isAiming) {
                    aimbot.isAiming = true;
                    aimbot.reset(); // Reset PID/Kalman when starting to aim
                    std::cout << "Aiming: ON" << std::endl;
                }
                aimingActive = true;
                
                // Process detections, get tracked target
                auto trackTimingStart = TimingStart(timing);
                trackedTarget = aimbot.processDetections(detections, centerX, centerY);
                AddTimingMs(timing, timing.trackMs, trackTimingStart);
                
                if (trackedTarget) {
                    if (Config.control_loop_enabled) {
                        auto controlTimingStart = TimingStart(timing);
                        ControlTargetSnapshot snapshot;
                        snapshot.valid = true;
                        snapshot.aimingActive = true;
                        snapshot.hotkeyPressed = hotkeyPressed;
                        snapshot.windowOk = windowOk;
                        snapshot.targetX = trackedTarget->first;
                        snapshot.targetY = trackedTarget->second;
                        snapshot.centerX = centerX;
                        snapshot.centerY = centerY;
                        snapshot.deadzoneRadiusPx = aimbot.currentControlDeadzoneRadiusPx();
                        snapshot.trackId = aimbot.activeTrackId();
                        snapshot.targetVersion = frameIndex + 1;
                        lastPublishedTargetVersion = snapshot.targetVersion;
                        controlLoop.publishTarget(snapshot);
                        outputOk = true;
                        AddTimingMs(timing, timing.controlMs, controlTimingStart);
                    } else {
                        // Single-loop path: output once per detection loop.
                        auto controlTimingStart = TimingStart(timing);
                        auto [moveX, moveY] = aimbot.computeMouseOutputMove(
                            trackedTarget->first, trackedTarget->second,
                            centerX, centerY
                        );
                        AddTimingMs(timing, timing.controlMs, controlTimingStart);

                        auto outputTimingStart = TimingStart(timing);
                        if (moveX != 0 || moveY != 0) {
                            outputOk = mouseOutput.movePixels(moveX, moveY);
                            LogMouseOutputEvents(runtimeLogger, mouseOutput);
                        } else {
                            outputOk = true;
                        }
                        if (!outputOk && (moveX != 0 || moveY != 0)) {
                            const auto failureNow = std::chrono::steady_clock::now();
                            if (lastMouseOutputFailureLogTime == std::chrono::steady_clock::time_point{} ||
                                std::chrono::duration<float>(failureNow - lastMouseOutputFailureLogTime).count() >= 1.0f) {
                                runtimeLogger.warn("Control output failed: " + mouseOutput.statusText());
                                lastMouseOutputFailureLogTime = failureNow;
                            }
                        }
                        const ControlPipelineDebug& controlDebug = aimbot.lastControlDebug();
                        const bool shouldHoldLeft = AutoFireCanPressLeft() &&
                                                    autoFireHotkeyPressed &&
                                                    controlDebug.computed &&
                                                    controlDebug.insideDeadzone;
                        const bool autoFireOutputOk = SetAutoFireButtonHeld(
                            runtimeLogger,
                            mouseOutput,
                            singleLoopAutoFireButtonHeld,
                            shouldHoldLeft,
                            lastAutoFireOutputFailureLogTime);
                        outputOk = outputOk && autoFireOutputOk;
                        aimbot.setLastOutputOk(outputOk);
                        AddTimingMs(timing, timing.outputMs, outputTimingStart);
                    }
                } else {
                    if (aimbot.lastTargetDebug().suppressed) {
                        ControlTargetSnapshot snapshot;
                        snapshot.valid = true;
                        snapshot.aimingActive = true;
                        snapshot.hotkeyPressed = hotkeyPressed;
                        snapshot.windowOk = windowOk;
                        snapshot.suppressOutput = true;
                        snapshot.targetX = centerX;
                        snapshot.targetY = centerY;
                        snapshot.centerX = centerX;
                        snapshot.centerY = centerY;
                        snapshot.deadzoneRadiusPx = aimbot.currentControlDeadzoneRadiusPx();
                        snapshot.trackId = aimbot.activeTrackId();
                        snapshot.targetVersion = lastPublishedTargetVersion;
                        controlLoop.publishTarget(snapshot);
                        outputOk = true;
                    } else {
                        controlLoop.publishTarget(ControlTargetSnapshot{});
                        lastPublishedTargetVersion = 0;
                        aimbot.resetSingleLoopControl();
                    }
                    if (!Config.control_loop_enabled) {
                        SetAutoFireButtonHeld(runtimeLogger, mouseOutput, singleLoopAutoFireButtonHeld, false,
                                              lastAutoFireOutputFailureLogTime);
                    }
                }
            } else {
                if (aimbot.isAiming) {
                    aimbot.isAiming = false;
                    aimbot.reset();
                    controlLoop.publishTarget(ControlTargetSnapshot{});
                    lastPublishedTargetVersion = 0;
                    std::cout << "Aiming: OFF" << std::endl;
                }
                if (!Config.control_loop_enabled) {
                    SetAutoFireButtonHeld(runtimeLogger, mouseOutput, singleLoopAutoFireButtonHeld, false,
                                          lastAutoFireOutputFailureLogTime);
                }
            }
        } else {
            controlLoop.setAutoFireHotkeyPressed(false);
            controlLoop.publishTarget(ControlTargetSnapshot{});
            lastPublishedTargetVersion = 0;
            if (!Config.control_loop_enabled) {
                SetAutoFireButtonHeld(runtimeLogger, mouseOutput, singleLoopAutoFireButtonHeld, false,
                                      lastAutoFireOutputFailureLogTime);
            }
        }
        LogMouseOutputEvents(runtimeLogger, mouseOutput);

        // Convert detection coordinates from capture region to screen coordinates for overlay
        auto coordsTimingStart = TimingStart(timing);
        const int offsetX = grabber.GetCaptureOffsetX();
        const int offsetY = grabber.GetCaptureOffsetY();
        const ControlLoopStats controlStatsSnapshot = controlLoop.stats();
        const ControlPipelineDebug controlDebugSnapshot = Config.control_loop_enabled
            ? ControlDebugFromLoopStats(controlStatsSnapshot)
            : aimbot.lastControlDebug();

        if (Config.debug_control_output && aimingActive && ++debugFrameCounter % 5 == 0) {
            const std::vector<TrackedTarget> debugTracks = aimbot.trackedTargets();
            LogDetailedDebugFrame(
                frameIndex,
                detections,
                debugTracks,
                trackedTarget,
                aimbot.lastTargetDebug(),
                controlDebugSnapshot,
                centerX,
                centerY,
                captureW,
                captureH,
                offsetX,
                offsetY,
                fps,
                hotkeyPressed,
                windowOk,
                aimingActive,
                mouseOutputConfig,
                mouseOutput.statusText(),
                controlStatsSnapshot);
            LogTargetGeometry(
                trackedTarget,
                detections,
                debugTracks,
                centerX,
                centerY,
                offsetX,
                offsetY);
        }
        
        std::vector<Detection> screenDetections = detections;
        for (auto& det : screenDetections) {
            det.box.x += offsetX;
            det.box.y += offsetY;
        }
        
        // Convert tracked target to screen coordinates
        std::optional<std::pair<float, float>> screenTrackedTarget = std::nullopt;
        if (trackedTarget) {
            screenTrackedTarget = std::make_pair(
                trackedTarget->first + offsetX,
                trackedTarget->second + offsetY
            );
        }

        std::vector<TrackedTarget> screenTrackedTargets;
        if (aimingActive) {
            screenTrackedTargets = aimbot.trackedTargets();
            for (auto& target : screenTrackedTargets) {
                target.aimPoint.x += static_cast<float>(offsetX);
                target.aimPoint.y += static_cast<float>(offsetY);
                target.detection.box.x += offsetX;
                target.detection.box.y += offsetY;
            }
        }
        AddTimingMs(timing, timing.coordsMs, coordsTimingStart);
        
        // Update Overlay with screen coordinates
        auto overlayUpdateTimingStart = TimingStart(timing);
        overlay.Update(screenDetections, screenTrackedTarget, aimingActive, 
                      aimbot.getTrackingState(), fps, screenTrackedTargets);
        AddTimingMs(timing, timing.overlayUpdateMs, overlayUpdateTimingStart);
        auto overlayRenderTimingStart = TimingStart(timing);
        overlay.Render();
        AddTimingMs(timing, timing.overlayRenderMs, overlayRenderTimingStart);
        
        // FPS calculation
        frameCount++;
        auto now = std::chrono::steady_clock::now();
        float elapsed = std::chrono::duration<float>(now - lastPrintTime).count();
        if (elapsed >= 1.0f) {
            fps = static_cast<float>(frameCount) / elapsed;
            frameCount = 0;
            lastPrintTime = now;
        }

        if (timing.enabled && ++timingFrameCounter % 30 == 0) {
            const bool timingOutputOk = Config.control_loop_enabled
                ? controlStatsSnapshot.lastOutputOk
                : outputOk;
            LogTimingFrame(
                frameIndex,
                timing,
                controlStatsSnapshot,
                ElapsedMs(frameStart, now),
                fps,
                captureOk,
                detections.size(),
                aimingActive,
                timingOutputOk);
        }
    }

    controlLoop.stop();
    SetAutoFireButtonHeld(runtimeLogger, mouseOutput, singleLoopAutoFireButtonHeld, false,
                          lastAutoFireOutputFailureLogTime);
    return 0;
}
