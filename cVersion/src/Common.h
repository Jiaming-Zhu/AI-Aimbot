#pragma once
#include <opencv2/opencv.hpp>
#include <cmath>
#include <optional>
#include <limits>

/**
 * Detection result structure
 */
struct Detection {
    int class_id;
    float confidence;
    cv::Rect box;
    
    // Get center point
    cv::Point2f getCenter() const {
        return cv::Point2f(
            box.x + box.width / 2.0f,
            box.y + box.height / 2.0f
        );
    }
    
    // Get aim point (with offset)
    cv::Point2f getAimPoint(float offsetY = 0.2f) const {
        return cv::Point2f(
            box.x + box.width / 2.0f,
            box.y + box.height * offsetY
        );
    }
    
    // Get box area
    int getArea() const {
        return box.width * box.height;
    }
};

/**
 * Target selection helper class
 */
class TargetSelector {
public:
    /**
     * Select closest target to crosshair
     * @param detections Detection results list
     * @param centerX Crosshair X coordinate
     * @param centerY Crosshair Y coordinate
     * @param confThreshold Confidence threshold
     * @param classFilter Class filter (-1 = no filter)
     * @param aimOffsetY Aim point Y offset (0-1)
     * @return Index of closest target, or -1 if no valid target
     */
    static int selectClosest(
        const std::vector<Detection>& detections,
        float centerX, float centerY,
        float confThreshold = 0.25f,
        int classFilter = -1,
        float aimOffsetY = 0.2f
    ) {
        int closestIdx = -1;
        float minDistSq = std::numeric_limits<float>::max();
        
        for (size_t i = 0; i < detections.size(); ++i) {
            const auto& det = detections[i];
            
            // Confidence filter
            if (det.confidence < confThreshold) continue;
            
            // Class filter
            if (classFilter >= 0 && det.class_id != classFilter) continue;
            
            // Calculate distance from aim point to crosshair
            cv::Point2f aimPt = det.getAimPoint(aimOffsetY);
            float dx = aimPt.x - centerX;
            float dy = aimPt.y - centerY;
            float distSq = dx * dx + dy * dy;
            
            if (distSq < minDistSq) {
                minDistSq = distSq;
                closestIdx = static_cast<int>(i);
            }
        }
        
        return closestIdx;
    }
    
    /**
     * Select target with highest confidence
     */
    static int selectHighestConfidence(
        const std::vector<Detection>& detections,
        float confThreshold = 0.25f,
        int classFilter = -1
    ) {
        int bestIdx = -1;
        float maxConf = confThreshold;
        
        for (size_t i = 0; i < detections.size(); ++i) {
            const auto& det = detections[i];
            
            // Class filter
            if (classFilter >= 0 && det.class_id != classFilter) continue;
            
            if (det.confidence > maxConf) {
                maxConf = det.confidence;
                bestIdx = static_cast<int>(i);
            }
        }
        
        return bestIdx;
    }
    
    /**
     * Select largest target (largest box area)
     */
    static int selectLargest(
        const std::vector<Detection>& detections,
        float confThreshold = 0.25f,
        int classFilter = -1
    ) {
        int bestIdx = -1;
        int maxArea = 0;
        
        for (size_t i = 0; i < detections.size(); ++i) {
            const auto& det = detections[i];
            
            // Confidence filter
            if (det.confidence < confThreshold) continue;
            
            // Class filter
            if (classFilter >= 0 && det.class_id != classFilter) continue;
            
            int area = det.getArea();
            if (area > maxArea) {
                maxArea = area;
                bestIdx = static_cast<int>(i);
            }
        }
        
        return bestIdx;
    }
    
    /**
     * Select target by mode
     * @param mode Selection mode: 0=closest, 1=highest confidence, 2=largest
     */
    static int selectTarget(
        const std::vector<Detection>& detections,
        int mode,
        float centerX, float centerY,
        float confThreshold = 0.25f,
        int classFilter = -1,
        float aimOffsetY = 0.2f
    ) {
        switch (mode) {
            case 0:
                return selectClosest(detections, centerX, centerY, confThreshold, classFilter, aimOffsetY);
            case 1:
                return selectHighestConfidence(detections, confThreshold, classFilter);
            case 2:
                return selectLargest(detections, confThreshold, classFilter);
            default:
                return selectClosest(detections, centerX, centerY, confThreshold, classFilter, aimOffsetY);
        }
    }
};
