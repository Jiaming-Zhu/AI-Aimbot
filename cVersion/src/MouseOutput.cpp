#include "MouseOutput.h"

#include "InputController.h"

#include <algorithm>
#include <iostream>
#include <sstream>

namespace {

int clampSegments(int segments) {
    return std::clamp(segments, 1, 255);
}

int safeBaud(int baud) {
    return baud > 0 ? baud : 115200;
}

int safeReconnectInterval(int intervalMs) {
    return intervalMs > 0 ? intervalMs : 0;
}

bool makcuConnectionFieldsChanged(const MouseOutputConfig& a, const MouseOutputConfig& b) {
    return a.backend != b.backend ||
           a.makcuPort != b.makcuPort ||
           a.makcuBaud != b.makcuBaud ||
           a.protocol != b.protocol;
}

} // namespace

void Win32MouseOutput::movePixels(int dx, int dy) {
    InputController::moveMousePixels(dx, dy);
}

void Win32MouseOutput::setLeftButton(bool down) {
    InputController::setLeftButton(down);
}

MouseOutputRouter::MouseOutputRouter()
    : m_ownedWin32(std::make_unique<Win32MouseOutput>()),
      m_ownedMakcuSerial(std::make_unique<MakcuSerialPort>()),
      m_win32Output(m_ownedWin32.get()),
      m_makcuSerial(m_ownedMakcuSerial.get()) {
}

MouseOutputRouter::MouseOutputRouter(IWin32MouseOutput* win32Output, IMakcuSerialPort* makcuSerial)
    : m_win32Output(win32Output),
      m_makcuSerial(makcuSerial) {
}

MouseOutputRouter::~MouseOutputRouter() = default;

void MouseOutputRouter::configure(const MouseOutputConfig& config) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const bool closeMakcu = makcuConnectionFieldsChanged(m_config, config);
    m_config = config;
    m_config.makcuBaud = safeBaud(m_config.makcuBaud);
    m_config.makcuMoveSegments = clampSegments(m_config.makcuMoveSegments);
    m_config.makcuReconnectIntervalMs = safeReconnectInterval(m_config.makcuReconnectIntervalMs);

    if (closeMakcu && m_makcuSerial) {
        m_makcuSerial->close();
        m_lastConnectAttempt = {};
    }
}

bool MouseOutputRouter::movePixels(int dx, int dy) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (dx == 0 && dy == 0) {
        return false;
    }

    if (m_config.backend == MouseOutputBackend::Win32) {
        if (m_win32Output) {
            m_win32Output->movePixels(dx, dy);
            return true;
        }
        m_lastError = "Win32 mouse output is unavailable";
        return false;
    }

    if (!ensureMakcuConnected()) {
        return fallbackToWin32(dx, dy);
    }

    const std::vector<uint8_t> command = MakcuProtocol::BuildMove(
        m_config.protocol,
        dx,
        dy,
        m_config.makcuMoveSegments);
    if (command.empty()) {
        m_lastError = "MAKCU unsupported protocol";
        emitEvent(m_lastError);
        return fallbackToWin32(dx, dy);
    }

    if (m_config.makcuLogIo) {
        emitEvent("MAKCU TX " + std::string(command.begin(), command.end()));
    }

    if (m_makcuSerial->writeAll(command)) {
        return true;
    }

    m_lastError = m_makcuSerial->lastError();
    emitEvent("MAKCU write failed: " + m_lastError);
    m_makcuSerial->close();
    return fallbackToWin32(dx, dy);
}

bool MouseOutputRouter::movePixelsMakcuOnly(int dx, int dy) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (dx == 0 && dy == 0) {
        return false;
    }

    if (m_config.backend != MouseOutputBackend::Makcu) {
        m_lastError = "MAKCU backend is not selected";
        emitEvent(m_lastError);
        return false;
    }

    if (!ensureMakcuConnected()) {
        return false;
    }

    const std::vector<uint8_t> command = MakcuProtocol::BuildMove(
        m_config.protocol,
        dx,
        dy,
        m_config.makcuMoveSegments);
    if (command.empty()) {
        m_lastError = "MAKCU unsupported protocol";
        emitEvent(m_lastError);
        return false;
    }

    if (m_config.makcuLogIo) {
        emitEvent("MAKCU TX " + std::string(command.begin(), command.end()));
    }

    if (m_makcuSerial->writeAll(command)) {
        return true;
    }

    m_lastError = m_makcuSerial->lastError();
    emitEvent("MAKCU write failed: " + m_lastError);
    m_makcuSerial->close();
    return false;
}

bool MouseOutputRouter::setLeftButton(bool down) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_config.backend == MouseOutputBackend::Win32) {
        if (m_win32Output) {
            m_win32Output->setLeftButton(down);
            return true;
        }
        m_lastError = "Win32 mouse output is unavailable";
        return false;
    }

    if (!ensureMakcuConnected(!down)) {
        return dropLeftButton(down);
    }

    const std::vector<uint8_t> command = MakcuProtocol::BuildLeftButton(
        m_config.protocol,
        down);
    if (command.empty()) {
        m_lastError = "MAKCU unsupported protocol";
        emitEvent(m_lastError);
        return dropLeftButton(down);
    }

    if (m_config.makcuLogIo) {
        emitEvent("MAKCU TX " + std::string(command.begin(), command.end()));
    }

    if (m_makcuSerial->writeAll(command)) {
        return true;
    }

    m_lastError = m_makcuSerial->lastError();
    emitEvent("MAKCU write failed: " + m_lastError);
    m_makcuSerial->close();
    return dropLeftButton(down);
}

bool MouseOutputRouter::connectNow() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_config.backend != MouseOutputBackend::Makcu) {
        return false;
    }
    return ensureMakcuConnected();
}

std::vector<std::string> MouseOutputRouter::drainEvents() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<std::string> events;
    events.swap(m_events);
    return events;
}

std::string MouseOutputRouter::statusText() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_config.backend == MouseOutputBackend::Win32) {
        return "Win32";
    }

    const std::string port = m_config.makcuPort.empty() ? "port-not-configured" : m_config.makcuPort;
    const std::string state = (m_makcuSerial && m_makcuSerial->isOpen()) ? "connected" : "disconnected";
    return "MAKCU " + port + " " + state;
}

bool MouseOutputRouter::ensureMakcuConnected(bool forceAttempt) {
    if (!m_makcuSerial) {
        m_lastError = "MAKCU serial backend is unavailable";
        emitEvent(m_lastError);
        return false;
    }
    if (m_makcuSerial->isOpen()) {
        return true;
    }
    if (m_config.makcuPort.empty()) {
        m_lastError = "MAKCU serial port is not configured";
        emitEvent(m_lastError);
        return false;
    }
    if (!forceAttempt && !canAttemptReconnect()) {
        if (!m_reconnectThrottleEventEmitted) {
            emitEvent("MAKCU reconnect throttled: " + m_lastError);
            m_reconnectThrottleEventEmitted = true;
        }
        return false;
    }

    m_lastConnectAttempt = std::chrono::steady_clock::now();
    m_reconnectThrottleEventEmitted = false;
    if (m_makcuSerial->open(m_config.makcuPort, m_config.makcuBaud)) {
        m_lastError.clear();
        emitEvent("MAKCU serial opened: " + m_config.makcuPort +
                  " baud=" + std::to_string(m_config.makcuBaud));
        return true;
    }

    m_lastError = m_makcuSerial->lastError();
    emitEvent("MAKCU open failed: " + m_lastError);
    return false;
}

bool MouseOutputRouter::canAttemptReconnect() const {
    if (m_lastConnectAttempt == std::chrono::steady_clock::time_point{}) {
        return true;
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - m_lastConnectAttempt);
    return elapsed.count() >= m_config.makcuReconnectIntervalMs;
}

bool MouseOutputRouter::fallbackToWin32(int dx, int dy) {
    if (!m_config.makcuFallbackToWin32 || !m_win32Output) {
        std::ostringstream message;
        message << "MAKCU dropped move (" << dx << "," << dy << ")";
        if (!m_lastError.empty()) {
            message << ": " << m_lastError;
        }
        emitEvent(message.str());
        return false;
    }

    m_win32Output->movePixels(dx, dy);
    emitEvent("MAKCU fallback to Win32: " + m_lastError);
    return true;
}

bool MouseOutputRouter::dropLeftButton(bool down) {
    std::ostringstream message;
    message << "MAKCU dropped left button " << (down ? "down" : "up");
    if (!m_lastError.empty()) {
        message << ": " << m_lastError;
    }
    emitEvent(message.str());
    return false;
}

void MouseOutputRouter::emitEvent(const std::string& message) {
    if (!message.empty()) {
        m_events.push_back(message);
    }
}

MouseOutputConfig MouseOutputConfigFromGlobal(GlobalConfig& config) {
    MouseOutputConfig output;
    output.backend = config.control_backend == 1 ? MouseOutputBackend::Makcu : MouseOutputBackend::Win32;
    output.makcuPort = config.makcu_port;
    output.makcuBaud = safeBaud(config.makcu_baud);
    output.protocol = MakcuProtocolType::Ascii;
    output.unsupportedProtocolRequested = config.makcu_protocol != 0;
    config.makcu_protocol = 0;
    output.makcuMoveSegments = clampSegments(config.makcu_move_segments);
    output.makcuFallbackToWin32 = config.makcu_fallback_to_win32;
    output.makcuReconnectIntervalMs = safeReconnectInterval(config.makcu_reconnect_interval_ms);
    output.makcuLogIo = config.makcu_log_io;
    return output;
}
