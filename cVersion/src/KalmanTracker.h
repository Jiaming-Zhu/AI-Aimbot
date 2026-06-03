#pragma once

#include <opencv2/opencv.hpp>
#include <chrono>
#include <cmath>
#include <optional>

/**
 * Kalman Filter Target Tracker
 * 
 * Features:
 * - 4D constant velocity model (x, y, vx, vy)
 * - Dynamic time step (dt)
 * - Teleport detection with auto reset
 * - Velocity clamping
 * - Confidence-based dynamic measurement noise
 * - Lost frame prediction (up to maxLostTime seconds)
 */
class KalmanTracker {
public:
    // Tracking state enum
    enum class TrackingState {
        TRACKING,   // Actively tracking
        PREDICTING, // Prediction mode (target lost but not timed out)
        LOST        // Target lost
    };

    KalmanTracker(
        float maxLostTime = 0.25f,       // Max lost time (seconds)
        float resetThreshold = 150.0f,   // Teleport reset threshold (pixels)
        float maxSpeed = 2000.0f,        // Max speed limit (pixels/second)
        float processNoise = 0.05f,      // Process noise Q (sensitivity)
        float measurementNoise = 1.0f    // Measurement noise R (smoothness)
    ) : m_maxLostTime(maxLostTime),
        m_resetThreshold(resetThreshold),
        m_maxSpeed(maxSpeed),
        m_processNoise(processNoise),
        m_measurementNoiseBase(measurementNoise),
        m_isTracking(false),
        m_trackingState(TrackingState::LOST) {
        initKalman();
    }

    /**
     * Update filter with detection
     * @param x Observed target X coordinate
     * @param y Observed target Y coordinate
     * @param confidence YOLO confidence
     * @return Filtered position (x, y)
     */
    std::pair<float, float> update(float x, float y, float confidence = 1.0f) {
        auto currentTime = std::chrono::steady_clock::now();
        
        // Initialize if first tracking or lost
        if (!m_isTracking || m_trackingState == TrackingState::LOST) {
            resetToPosition(x, y);
            m_isTracking = true;
            m_trackingState = TrackingState::TRACKING;
            m_lastSeenTime = currentTime;
            m_lastPredictTime = currentTime;
            return {x, y};
        }
        
        // Calculate dynamic dt
        float dt = std::chrono::duration<float>(currentTime - m_lastPredictTime).count();
        if (dt <= 0.0f) {
            dt = 0.001f;
        }
        updateTransitionMatrix(dt);
        
        // Predict first
        cv::Mat predicted = m_kf.predict();
        float predX = predicted.at<float>(0);
        float predY = predicted.at<float>(1);
        
        // Detect teleport (observation too far from prediction)
        float distance = std::sqrt((x - predX) * (x - predX) + (y - predY) * (y - predY));
        if (distance > m_resetThreshold) {
            // Target switch or teleport, reset filter
            resetToPosition(x, y);
            m_lastSeenTime = currentTime;
            m_lastPredictTime = currentTime;
            return {x, y};
        }
        
        // Normal update
        updateMeasurementNoise(confidence);
        cv::Mat measurement = (cv::Mat_<float>(2, 1) << x, y);
        m_kf.correct(measurement);
        clampVelocity();
        
        m_lastSeenTime = currentTime;
        m_lastPredictTime = currentTime;
        m_trackingState = TrackingState::TRACKING;
        
        float stateX = m_kf.statePost.at<float>(0);
        float stateY = m_kf.statePost.at<float>(1);
        return {stateX, stateY};
    }

    /**
     * Predict position without detection
     * @return Predicted position, or nullopt if timed out
     */
    std::optional<std::pair<float, float>> predict() {
        if (!m_isTracking) {
            return std::nullopt;
        }
        
        auto currentTime = std::chrono::steady_clock::now();
        
        // Check if exceeded max lost time
        float timeSinceSeen = std::chrono::duration<float>(currentTime - m_lastSeenTime).count();
        if (timeSinceSeen > m_maxLostTime) {
            m_trackingState = TrackingState::LOST;
            m_isTracking = false;
            return std::nullopt;
        }
        
        // Calculate dynamic dt
        float dt = std::chrono::duration<float>(currentTime - m_lastPredictTime).count();
        if (dt <= 0.0f) {
            dt = 0.001f;
        }
        updateTransitionMatrix(dt);
        
        // Predict
        cv::Mat predicted = m_kf.predict();
        clampVelocity();
        m_lastPredictTime = currentTime;
        m_trackingState = TrackingState::PREDICTING;
        
        return std::make_pair(predicted.at<float>(0), predicted.at<float>(1));
    }

    /**
     * Fully reset the tracker
     */
    void reset() {
        initKalman();
        m_isTracking = false;
        m_trackingState = TrackingState::LOST;
    }

    /**
     * Dynamically adjust parameters
     */
    void setParams(float processNoise = -1.0f, float measurementNoise = -1.0f) {
        if (processNoise >= 0.0f) {
            m_processNoise = processNoise;
            updateProcessNoise();
        }
        if (measurementNoise >= 0.0f) {
            m_measurementNoiseBase = measurementNoise;
        }
    }

    // Getters
    TrackingState getTrackingState() const { return m_trackingState; }
    bool isTracking() const { return m_isTracking; }
    
    const char* getTrackingStateString() const {
        switch (m_trackingState) {
            case TrackingState::TRACKING: return "TRACKING";
            case TrackingState::PREDICTING: return "PREDICTING";
            case TrackingState::LOST: return "LOST";
            default: return "UNKNOWN";
        }
    }

    // Parameter getters/setters
    float getMaxLostTime() const { return m_maxLostTime; }
    void setMaxLostTime(float val) { m_maxLostTime = val; }
    
    float getResetThreshold() const { return m_resetThreshold; }
    void setResetThreshold(float val) { m_resetThreshold = val; }
    
    float getMaxSpeed() const { return m_maxSpeed; }
    void setMaxSpeed(float val) { m_maxSpeed = val; }
    
    float getProcessNoise() const { return m_processNoise; }
    float getMeasurementNoiseBase() const { return m_measurementNoiseBase; }

private:
    void initKalman() {
        // 4D state [x, y, vx, vy], 2D measurement [x, y]
        m_kf = cv::KalmanFilter(4, 2, 0);
        
        // State transition matrix (dt updated dynamically in predict)
        // [x]     [1 0 dt 0 ] [x]
        // [y]  =  [0 1 0  dt] [y]
        // [vx]    [0 0 1  0 ] [vx]
        // [vy]    [0 0 0  1 ] [vy]
        m_kf.transitionMatrix = (cv::Mat_<float>(4, 4) <<
            1, 0, 1, 0,
            0, 1, 0, 1,
            0, 0, 1, 0,
            0, 0, 0, 1);
        
        // Measurement matrix (can only observe position)
        m_kf.measurementMatrix = (cv::Mat_<float>(2, 4) <<
            1, 0, 0, 0,
            0, 1, 0, 0);
        
        // Process noise covariance Q
        updateProcessNoise();
        
        // Measurement noise covariance R
        updateMeasurementNoise(1.0f);
        
        // Initial state covariance (high initial uncertainty)
        cv::setIdentity(m_kf.errorCovPost, cv::Scalar::all(100.0f));
        
        // Initial state
        m_kf.statePost = cv::Mat::zeros(4, 1, CV_32F);
    }

    void updateProcessNoise() {
        float q = m_processNoise;
        m_kf.processNoiseCov = (cv::Mat_<float>(4, 4) <<
            q, 0, 0, 0,
            0, q, 0, 0,
            0, 0, q * 2, 0,  // Velocity has higher uncertainty
            0, 0, 0, q * 2);
    }

    void updateMeasurementNoise(float confidence) {
        // High confidence -> small R (trust detection)
        // Low confidence -> large R (trust prediction)
        // Clamp confidence to [0.1, 1.0] to prevent division by zero
        float conf = std::max(0.1f, std::min(1.0f, confidence));
        float r = m_measurementNoiseBase / conf;
        m_kf.measurementNoiseCov = (cv::Mat_<float>(2, 2) <<
            r, 0,
            0, r);
    }

    void updateTransitionMatrix(float dt) {
        m_kf.transitionMatrix.at<float>(0, 2) = dt;
        m_kf.transitionMatrix.at<float>(1, 3) = dt;
    }

    void clampVelocity() {
        float vx = m_kf.statePost.at<float>(2);
        float vy = m_kf.statePost.at<float>(3);
        float speed = std::sqrt(vx * vx + vy * vy);
        
        if (speed > m_maxSpeed) {
            float scale = m_maxSpeed / speed;
            m_kf.statePost.at<float>(2) *= scale;
            m_kf.statePost.at<float>(3) *= scale;
        }
    }

    void resetToPosition(float x, float y) {
        m_kf.statePost = (cv::Mat_<float>(4, 1) << x, y, 0, 0);
        cv::setIdentity(m_kf.errorCovPost, cv::Scalar::all(100.0f));
    }

private:
    cv::KalmanFilter m_kf;
    
    // Parameters
    float m_maxLostTime;
    float m_resetThreshold;
    float m_maxSpeed;
    float m_processNoise;
    float m_measurementNoiseBase;
    
    // Tracking state
    bool m_isTracking;
    TrackingState m_trackingState;
    std::chrono::steady_clock::time_point m_lastSeenTime;
    std::chrono::steady_clock::time_point m_lastPredictTime;
};
