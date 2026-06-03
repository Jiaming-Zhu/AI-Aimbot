#pragma once

#include "Common.h"
#include "RobustTargetTracker.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

namespace DebugLog {

inline std::string formatPoint(float x, float y, int precision = 1) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision) << "(" << x << "," << y << ")";
    return oss.str();
}

inline std::string formatRect(const cv::Rect& box) {
    std::ostringstream oss;
    oss << "(" << box.x << "," << box.y << "," << box.width << "," << box.height << ")";
    return oss.str();
}

inline cv::Rect offsetRect(const cv::Rect& box, int offsetX, int offsetY) {
    return cv::Rect(box.x + offsetX, box.y + offsetY, box.width, box.height);
}

inline bool pointInsideRect(float x, float y, const cv::Rect& box) {
    return x >= static_cast<float>(box.x) &&
           y >= static_cast<float>(box.y) &&
           x <= static_cast<float>(box.x + box.width) &&
           y <= static_cast<float>(box.y + box.height);
}

inline const char* filterModeName(int mode) {
    switch (mode) {
        case 0: return "off";
        case 1: return "one_euro";
        case 2: return "kalman";
        default: return "unknown";
    }
}

inline bool detectionPassesFilter(
    const Detection& det,
    float confThreshold,
    int classFilter)
{
    return det.confidence >= confThreshold &&
           (classFilter < 0 || det.class_id == classFilter) &&
           det.box.width > 1 &&
           det.box.height > 1;
}

inline std::string formatDetection(
    int index,
    const Detection& det,
    float centerX,
    float centerY,
    float aimOffsetY,
    int offsetX,
    int offsetY,
    float confThreshold,
    int classFilter)
{
    const cv::Point2f aim = det.getAimPoint(aimOffsetY);
    const float errX = aim.x - centerX;
    const float errY = aim.y - centerY;
    const float dist = std::sqrt(errX * errX + errY * errY);
    const cv::Rect screenBox = offsetRect(det.box, offsetX, offsetY);

    std::ostringstream oss;
    oss << "d" << index
        << "{pass=" << (detectionPassesFilter(det, confThreshold, classFilter) ? 1 : 0)
        << " cls=" << det.class_id
        << " conf=" << std::fixed << std::setprecision(2) << det.confidence
        << " box=" << formatRect(det.box)
        << " screen=" << formatRect(screenBox)
        << " aim=" << formatPoint(aim.x, aim.y)
        << " screenAim=" << formatPoint(aim.x + offsetX, aim.y + offsetY)
        << " err=" << formatPoint(errX, errY)
        << " dist=" << std::fixed << std::setprecision(1) << dist
        << " area=" << det.getArea()
        << "}";
    return oss.str();
}

inline std::string formatTrack(
    int index,
    const TrackedTarget& track,
    float aimOffsetY,
    int offsetX,
    int offsetY)
{
    const cv::Point2f detAim = track.detection.getAimPoint(aimOffsetY);
    std::ostringstream oss;
    oss << "t" << index
        << "{id=" << track.trackId
        << " active=" << (track.active ? 1 : 0)
        << " lost=" << (track.lost ? 1 : 0)
        << " fresh=" << (track.freshDetection ? 1 : 0)
        << " low=" << (track.lowConfidenceUpdate ? 1 : 0)
        << " age=" << track.age
        << " hits=" << track.hits
        << " lostT=" << std::fixed << std::setprecision(3) << track.lostTime
        << " cls=" << track.detection.class_id
        << " conf=" << std::fixed << std::setprecision(2) << track.detection.confidence
        << " box=" << formatRect(track.detection.box)
        << " screen=" << formatRect(offsetRect(track.detection.box, offsetX, offsetY))
        << " detAim=" << formatPoint(detAim.x, detAim.y)
        << " aim=" << formatPoint(track.aimPoint.x, track.aimPoint.y)
        << " screenAim=" << formatPoint(track.aimPoint.x + offsetX, track.aimPoint.y + offsetY)
        << "}";
    return oss.str();
}

inline std::string formatPair(float x, float y, int precision = 2) {
    return formatPoint(x, y, precision);
}

} // namespace DebugLog
