#pragma once

#include "Config.h"
#include "makcu/MakcuProtocol.h"
#include "makcu/MakcuSerialPort.h"

#include <chrono>
#include <mutex>
#include <memory>
#include <string>
#include <vector>

class IWin32MouseOutput {
public:
    virtual ~IWin32MouseOutput() = default;
    virtual void movePixels(int dx, int dy) = 0;
    virtual void setLeftButton(bool down) = 0;
};

class Win32MouseOutput : public IWin32MouseOutput {
public:
    void movePixels(int dx, int dy) override;
    void setLeftButton(bool down) override;
};

enum class MouseOutputBackend {
    Win32 = 0,
    Makcu = 1
};

struct MouseOutputConfig {
    MouseOutputBackend backend = MouseOutputBackend::Win32;
    std::string makcuPort = "";
    int makcuBaud = 115200;
    MakcuProtocolType protocol = MakcuProtocolType::Ascii;
    bool unsupportedProtocolRequested = false;
    int makcuMoveSegments = 1;
    bool makcuFallbackToWin32 = true;
    int makcuReconnectIntervalMs = 1000;
    bool makcuLogIo = false;
};

class MouseOutputRouter {
public:
    MouseOutputRouter();
    MouseOutputRouter(IWin32MouseOutput* win32Output, IMakcuSerialPort* makcuSerial);
    ~MouseOutputRouter();

    void configure(const MouseOutputConfig& config);
    bool connectNow();
    bool movePixels(int dx, int dy);
    bool movePixelsMakcuOnly(int dx, int dy);
    bool setLeftButton(bool down);
    std::vector<std::string> drainEvents();
    std::string statusText() const;

private:
    bool ensureMakcuConnected(bool forceAttempt = false);
    bool canAttemptReconnect() const;
    bool fallbackToWin32(int dx, int dy);
    bool dropLeftButton(bool down);
    void emitEvent(const std::string& message);

    mutable std::mutex m_mutex;
    std::unique_ptr<IWin32MouseOutput> m_ownedWin32;
    std::unique_ptr<IMakcuSerialPort> m_ownedMakcuSerial;
    IWin32MouseOutput* m_win32Output = nullptr;
    IMakcuSerialPort* m_makcuSerial = nullptr;
    MouseOutputConfig m_config;
    std::chrono::steady_clock::time_point m_lastConnectAttempt{};
    std::string m_lastError;
    std::vector<std::string> m_events;
    bool m_reconnectThrottleEventEmitted = false;
};

MouseOutputConfig MouseOutputConfigFromGlobal(GlobalConfig& config);
