#pragma once

#include <chrono>
#include <cmath>

/**
 * PID Controller
 * Used for smooth mouse movement to avoid jitter
 */
class PIDController {
public:
    float Kp;  // Proportional coefficient
    float Ki;  // Integral coefficient
    float Kd;  // Derivative coefficient
    float maxIntegral;  // Anti-windup: max integral value
    float maxOutput;    // Max output clamp

    PIDController(float kp = 1.75f, float ki = 0.1f, float kd = 0.0f,
                  float maxInt = 100.0f, float maxOut = 150.0f)
        : Kp(kp), Ki(ki), Kd(kd), maxIntegral(maxInt), maxOutput(maxOut),
          m_integral(0.0f), m_previousError(0.0f), m_output(0.0f) {
        m_previousTime = std::chrono::steady_clock::now();
    }

    /**
     * Compute PID output
     * @param error Current error (target position - current position)
     * @return PID output value
     */
    float compute(float error) {
        auto currentTime = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(currentTime - m_previousTime).count();
        
        // Prevent division by zero
        if (dt <= 0.0f) {
            dt = 0.001f;
        }
        
        // Limit dt to prevent huge jumps after pause
        if (dt > 0.1f) {
            dt = 0.1f;
        }

        // P term
        float pTerm = Kp * error;
        
        // I term (integral) with anti-windup
        m_integral += error * dt;
        // Clamp integral to prevent windup
        if (m_integral > maxIntegral) m_integral = maxIntegral;
        if (m_integral < -maxIntegral) m_integral = -maxIntegral;
        float iTerm = Ki * m_integral;
        
        // D term (derivative)
        float dTerm = Kd * (error - m_previousError) / dt;
        
        // Calculate output
        m_output = pTerm + iTerm + dTerm;
        
        // Clamp output to prevent huge mouse movements
        if (m_output > maxOutput) m_output = maxOutput;
        if (m_output < -maxOutput) m_output = -maxOutput;
        
        // Save state
        m_previousError = error;
        m_previousTime = currentTime;
        
        return m_output;
    }

    /**
     * Reset PID controller state
     */
    void reset() {
        m_integral = 0.0f;
        m_previousError = 0.0f;
        m_output = 0.0f;
        m_previousTime = std::chrono::steady_clock::now();
    }

    /**
     * Get current output value
     */
    float getOutput() const { return m_output; }

    /**
     * Set PID parameters
     */
    void setParams(float kp, float ki, float kd, float maxInt = -1.0f, float maxOut = -1.0f) {
        Kp = kp;
        Ki = ki;
        Kd = kd;
        if (maxInt >= 0.0f) maxIntegral = maxInt;
        if (maxOut >= 0.0f) maxOutput = maxOut;
    }

private:
    float m_integral;
    float m_previousError;
    float m_output;
    std::chrono::steady_clock::time_point m_previousTime;
};
