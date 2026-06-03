#include "RuntimeArgs.h"
#include "AimbotControlEngine.h"
#include "Config.h"
#include "ConfigIO.h"
#include "ControlLoop.h"
#include "MouseOutput.h"
#include "OutputTiming.h"
#include "makcu/MakcuProtocol.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <windows.h>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool containsEvent(const std::vector<std::string>& events, const std::string& needle) {
    for (const auto& event : events) {
        if (event.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

class FakeWin32MouseOutput : public IWin32MouseOutput {
public:
    void movePixels(int dx, int dy) override {
        moves.push_back({dx, dy});
    }

    std::vector<std::pair<int, int>> moves;
};

class FakeMakcuSerialPort : public IMakcuSerialPort {
public:
    bool open(const std::string& requestedPort, int requestedBaud) override {
        ++openCalls;
        port = requestedPort;
        baud = requestedBaud;
        opened = !failOpen;
        return opened;
    }

    void close() override {
        opened = false;
    }

    bool isOpen() const override {
        return opened;
    }

    bool writeAll(const std::vector<uint8_t>& data) override {
        ++writeCalls;
        writes.push_back(std::string(data.begin(), data.end()));
        if (!writeSucceeds) {
            opened = false;
            return false;
        }
        return true;
    }

    std::string lastError() const override {
        return "fake serial error";
    }

    bool opened = false;
    bool failOpen = false;
    bool writeSucceeds = true;
    int openCalls = 0;
    int writeCalls = 0;
    int baud = 0;
    std::string port;
    std::vector<std::string> writes;
};

void namedArgumentsAreParsed() {
    const char* argv[] = {
        "AI_Aimbot_CPP.exe",
        "--model", "models/hpre.engine",
        "--config", "aimbot_config.ini",
        "--log-dir", "logs",
        "--log-file", "logs/runtime.log"
    };

    RuntimeArgs args = RuntimeArgs::Parse(9, const_cast<char**>(argv));
    require(args.modelPath == "models/hpre.engine", "named --model should parse");
    require(args.configPath == "aimbot_config.ini", "named --config should parse");
    require(args.logDir == "logs", "named --log-dir should parse");
    require(args.logFile == "logs/runtime.log", "named --log-file should parse");
}

void positionalModelStillWorks() {
    const char* argv[] = { "AI_Aimbot_CPP.exe", "models/yolo11s.engine" };
    RuntimeArgs args = RuntimeArgs::Parse(2, const_cast<char**>(argv));
    require(args.modelPath == "models/yolo11s.engine", "positional model path should still parse");
}

void controlOutputConfigLoadsMakcuValues() {
    const char* path = "control_runtime_test_config.ini";
    {
        std::ofstream file(path);
        file << "[ControlOutput]\n";
        file << "control_backend=1\n";
        file << "makcu_port=COM7\n";
        file << "makcu_baud=921600\n";
        file << "makcu_protocol=1\n";
        file << "makcu_move_segments=4\n";
        file << "makcu_fallback_to_win32=1\n";
        file << "makcu_reconnect_interval_ms=1500\n";
        file << "makcu_log_io=1\n";
        file << "makcu_test_nonce=7\n";
        file << "makcu_test_dx=20\n";
        file << "makcu_test_dy=-5\n";
    }

    Config.control_backend = 0;
    Config.makcu_port = "";
    Config.makcu_baud = 115200;
    Config.makcu_protocol = 0;
    Config.makcu_move_segments = 1;
    Config.makcu_fallback_to_win32 = false;
    Config.makcu_reconnect_interval_ms = 1000;
    Config.makcu_log_io = false;
    Config.makcu_test_nonce = 0;
    Config.makcu_test_dx = 20;
    Config.makcu_test_dy = 0;

    ConfigIO::Load(path);
    std::remove(path);

    require(Config.control_backend == 1, "control backend should load MAKCU");
    require(Config.makcu_port == "COM7", "MAKCU port should load");
    require(Config.makcu_baud == 921600, "MAKCU baud should load");
    require(Config.makcu_protocol == 0, "Reserved V2 protocol should normalize to ASCII");
    require(Config.makcu_move_segments == 4, "MAKCU move segments should load");
    require(Config.makcu_fallback_to_win32, "MAKCU fallback should load");
    require(Config.makcu_reconnect_interval_ms == 1500, "MAKCU reconnect interval should load");
    require(Config.makcu_log_io, "MAKCU IO logging should load");
    require(Config.makcu_test_nonce == 7, "MAKCU backend test nonce should load");
    require(Config.makcu_test_dx == 20, "MAKCU backend test dx should load");
    require(Config.makcu_test_dy == -5, "MAKCU backend test dy should load");
}

void aimFilterModeLoadsAndNormalizes() {
    const char* path = "control_runtime_filter_config.ini";
    {
        std::ofstream file(path);
        file << "[ControlStability]\n";
        file << "aim_filter_mode=2\n";
        file << "one_euro_enabled=1\n";
    }

    Config.aim_filter_mode = 0;
    Config.one_euro_enabled = false;

    ConfigIO::Load(path);
    std::remove(path);

    require(Config.aim_filter_mode == 2, "Explicit aim_filter_mode should load Kalman mode");
    require(!Config.one_euro_enabled, "Kalman mode should make One Euro inactive");

    {
        std::ofstream file(path);
        file << "[ControlStability]\n";
        file << "aim_filter_mode=99\n";
    }

    Config.aim_filter_mode = 1;
    ConfigIO::Load(path);
    std::remove(path);

    require(Config.aim_filter_mode == 0, "Invalid aim_filter_mode should normalize to off");
}

void debugTimingOutputConfigLoads() {
    const char* path = "control_runtime_debug_timing_config.ini";
    {
        std::ofstream file(path);
        file << "[ControlStability]\n";
        file << "debug_timing_output=1\n";
    }

    Config.debug_timing_output = false;

    ConfigIO::Load(path);
    std::remove(path);

    require(Config.debug_timing_output, "debug timing output should load");
}

void motionControlConfigLoads() {
    const char* path = "control_runtime_motion_config.ini";
    {
        std::ofstream file(path);
        file << "[ControlStability]\n";
        file << "control_loop_enabled=1\n";
        file << "aim_smoothness=50\n";
        file << "motion_advanced_override_enabled=1\n";
        file << "motion_max_step_px=6\n";
        file << "motion_near_max_step_px=2.5\n";
        file << "motion_near_radius_px=40\n";
        file << "motion_max_speed_px_s=1800\n";
        file << "motion_max_accel_px_s2=24000\n";
        file << "motion_steps=12\n";
        file << "motion_replan_threshold_px=35\n";
        file << "motion_replan_blend=0.35\n";
        file << "lock_start_max_error_px=220\n";
    }

    Config.control_loop_enabled = false;
    Config.aim_smoothness = 1;
    Config.motion_advanced_override_enabled = false;
    Config.motion_max_step_px = 0.0f;
    Config.motion_steps = 1;

    ConfigIO::Load(path);
    std::remove(path);

    require(Config.control_loop_enabled, "control loop should load");
    require(Config.aim_smoothness == 50, "aim smoothness should load");
    require(Config.motion_advanced_override_enabled, "motion advanced override flag should load");
    require(Config.motion_steps == 12, "motion steps should load");
    require(Config.motion_max_step_px == 6.0f, "max step should load");
}

void outputTimingChoosesSafeTickFromSlowOutput() {
    OutputTiming timing;
    OutputTimingConfig config;
    config.targetTickMs = 2;
    config.minTickMs = 1;
    config.maxTickMs = 10;
    config.safetyMultiplier = 1.25f;

    for (int i = 0; i < 64; ++i) {
        timing.observeOutputMs(0.20f);
    }
    require(timing.effectiveTickMs(config) == 2, "fast output should keep target tick");

    for (int i = 0; i < 64; ++i) {
        timing.observeOutputMs(2.40f);
    }
    require(timing.effectiveTickMs(config) >= 3, "slow output should raise effective tick");
}

void makcuAsciiMoveBytesMatchDebugger() {
    auto data = MakcuProtocol::BuildAsciiMove(10, -3, 1);
    require(std::string(data.begin(), data.end()) == "km.move(10,-3)\r\n",
            "ASCII move bytes should match makcu debugger");
}

void makcuAsciiSegmentedMoveBytesMatchDebugger() {
    auto data = MakcuProtocol::BuildAsciiMove(100, 50, 8);
    require(std::string(data.begin(), data.end()) == "km.move(100,50,8)\r\n",
            "ASCII segmented move bytes should match makcu debugger");
}

void makcuUnsupportedProtocolBuildsNoCommand() {
    auto data = MakcuProtocol::BuildMove(MakcuProtocolType::V2Unsupported, 1, 2, 1);
    require(data.empty(), "Unsupported V2 protocol should not build an ASCII command");
}

void win32BackendSendsWin32Move() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Win32;
    router.configure(config);

    require(router.movePixels(7, -2), "Win32 backend should report successful output");
    require(win32.moves.size() == 1, "Win32 backend should move through Win32 output");
    require(win32.moves[0] == std::make_pair(7, -2), "Win32 backend should preserve delta");
    require(serial.writeCalls == 0, "Win32 backend should not write serial data");
}

void makcuBackendSendsAsciiMove() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM7";
    config.makcuBaud = 921600;
    config.makcuMoveSegments = 3;
    config.makcuFallbackToWin32 = true;
    router.configure(config);

    require(router.movePixels(12, -4), "MAKCU backend should report successful serial output");
    require(serial.openCalls == 1, "MAKCU backend should lazy-open serial port");
    require(serial.port == "COM7", "MAKCU backend should pass configured port");
    require(serial.baud == 921600, "MAKCU backend should pass configured baud");
    require(serial.writes.size() == 1, "MAKCU backend should write one command");
    require(serial.writes[0] == "km.move(12,-4,3)\r\n", "MAKCU backend should send ASCII move command");
    require(win32.moves.empty(), "MAKCU success should not fall back to Win32");
}

void makcuConnectNowOpensConfiguredSerial() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM7";
    config.makcuBaud = 921600;
    router.configure(config);

    require(router.connectNow(), "MAKCU connectNow should report successful connection");
    require(serial.openCalls == 1, "MAKCU connectNow should open serial once");
    require(serial.port == "COM7", "MAKCU connectNow should pass configured port");
    require(serial.baud == 921600, "MAKCU connectNow should pass configured baud");
    const auto events = router.drainEvents();
    require(containsEvent(events, "serial opened"), "MAKCU connectNow should emit open event");
}

void makcuWriteFailureFallsBackToWin32() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    serial.writeSucceeds = false;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM9";
    config.makcuFallbackToWin32 = true;
    router.configure(config);

    require(router.movePixels(5, 6), "MAKCU write failure should report fallback success");
    require(serial.writeCalls == 1, "MAKCU write failure should try serial once");
    require(win32.moves.size() == 1, "MAKCU write failure should fall back to Win32");
    require(win32.moves[0] == std::make_pair(5, 6), "MAKCU fallback should preserve delta");
    const auto events = router.drainEvents();
    require(containsEvent(events, "write failed"), "MAKCU write failure should emit a write-failed event");
    require(containsEvent(events, "fallback to Win32"), "MAKCU write failure should emit a fallback event");
}

void makcuTestMoveDoesNotFallbackToWin32() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    serial.writeSucceeds = false;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM9";
    config.makcuFallbackToWin32 = true;
    router.configure(config);

    require(!router.movePixelsMakcuOnly(20, 0), "MAKCU-only test move should fail on serial write failure");
    require(serial.writeCalls == 1, "MAKCU-only test move should try serial once");
    require(win32.moves.empty(), "MAKCU-only test move should not fall back to Win32");
    const auto events = router.drainEvents();
    require(containsEvent(events, "write failed"), "MAKCU-only test move should emit a write-failed event");
}

void makcuWriteFailureDropsWithoutFallback() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    serial.writeSucceeds = false;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM9";
    config.makcuFallbackToWin32 = false;
    router.configure(config);

    require(!router.movePixels(5, 6), "MAKCU write failure should report failure without fallback");
    require(serial.writeCalls == 1, "MAKCU no-fallback path should try serial once");
    require(win32.moves.empty(), "MAKCU no-fallback path should not move through Win32");
    const auto events = router.drainEvents();
    require(containsEvent(events, "write failed"), "MAKCU no-fallback path should emit a write-failed event");
    require(containsEvent(events, "dropped"), "MAKCU no-fallback path should emit a dropped event");
}

void makcuEmptyPortDropsWithReadableEvent() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "";
    config.makcuFallbackToWin32 = false;
    router.configure(config);

    require(!router.movePixels(3, 4), "MAKCU empty port should fail without fallback");
    require(serial.openCalls == 0, "MAKCU empty port should not open serial");
    require(win32.moves.empty(), "MAKCU empty port without fallback should not move Win32");
    const auto events = router.drainEvents();
    require(containsEvent(events, "port is not configured"), "MAKCU empty port should emit readable error event");
    require(containsEvent(events, "dropped"), "MAKCU empty port should emit dropped event");
}

void makcuUnsupportedProtocolDropsWithReadableEvent() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM7";
    config.protocol = MakcuProtocolType::V2Unsupported;
    config.makcuFallbackToWin32 = false;
    router.configure(config);

    require(!router.movePixels(3, 4), "Unsupported MAKCU protocol should fail without fallback");
    require(serial.writeCalls == 0, "Unsupported MAKCU protocol should not write serial data");
    const auto events = router.drainEvents();
    require(containsEvent(events, "unsupported protocol"), "Unsupported MAKCU protocol should emit readable event");
}

void zeroMoveSendsNothing() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM7";
    router.configure(config);

    require(!router.movePixels(0, 0), "Zero movement should not emit output");
    require(serial.openCalls == 0, "Zero movement should not open serial port");
    require(win32.moves.empty(), "Zero movement should not move through Win32");
}

void configMappingForcesReservedV2ToAscii() {
    Config.control_backend = 1;
    Config.makcu_port = "COM12";
    Config.makcu_baud = 115200;
    Config.makcu_protocol = 1;
    Config.makcu_move_segments = 2;
    Config.makcu_fallback_to_win32 = false;
    Config.makcu_reconnect_interval_ms = 250;
    Config.makcu_log_io = true;

    MouseOutputConfig config = MouseOutputConfigFromGlobal(Config);

    require(config.backend == MouseOutputBackend::Makcu, "Global config should map MAKCU backend");
    require(config.makcuPort == "COM12", "Global config should map MAKCU port");
    require(config.makcuBaud == 115200, "Global config should map MAKCU baud");
    require(config.protocol == MakcuProtocolType::Ascii, "Reserved V2 should be forced to ASCII");
    require(config.unsupportedProtocolRequested, "Reserved V2 mapping should expose unsupported flag");
    require(Config.makcu_protocol == 0, "Global mapping should normalize reserved V2 on the live config");
    require(config.makcuMoveSegments == 2, "Global config should map move segments");
    require(!config.makcuFallbackToWin32, "Global config should map fallback flag");
    require(config.makcuReconnectIntervalMs == 250, "Global config should map reconnect interval");
    require(config.makcuLogIo, "Global config should map IO log flag");
}

void mouseOutputConfigureMoveDrainOrderingSurvivesThreadSafetyGuard() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig makcuConfig;
    makcuConfig.backend = MouseOutputBackend::Makcu;
    makcuConfig.makcuPort = "COM7";
    makcuConfig.makcuBaud = 921600;
    makcuConfig.makcuMoveSegments = 2;
    router.configure(makcuConfig);
    require(router.movePixels(4, 5), "MAKCU move should succeed before reconfigure");

    MouseOutputConfig win32Config;
    win32Config.backend = MouseOutputBackend::Win32;
    router.configure(win32Config);
    require(router.movePixels(-3, 2), "Win32 move should succeed after reconfigure");

    const auto events = router.drainEvents();
    require(containsEvent(events, "serial opened"), "drain should preserve MAKCU open event");
    require(serial.writes.size() == 1, "MAKCU move should write once");
    require(win32.moves.size() == 1, "Win32 move should route after reconfigure");
    require(win32.moves[0] == std::make_pair(-3, 2), "Win32 reconfigured move should preserve delta");
}

void controlLoopStartsAndStopsWithoutTarget() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    ControlLoopConfig config;
    config.enabled = true;
    loop.configure(config);
    loop.start();
    Sleep(20);
    loop.stop();

    require(win32.moves.empty(), "control loop should not output without target");
}

} // namespace

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

    try {
        namedArgumentsAreParsed();
        positionalModelStillWorks();
        controlOutputConfigLoadsMakcuValues();
        aimFilterModeLoadsAndNormalizes();
        debugTimingOutputConfigLoads();
        motionControlConfigLoads();
        outputTimingChoosesSafeTickFromSlowOutput();
        makcuAsciiMoveBytesMatchDebugger();
        makcuAsciiSegmentedMoveBytesMatchDebugger();
        makcuUnsupportedProtocolBuildsNoCommand();
        win32BackendSendsWin32Move();
        makcuBackendSendsAsciiMove();
        makcuConnectNowOpensConfiguredSerial();
        makcuWriteFailureFallsBackToWin32();
        makcuTestMoveDoesNotFallbackToWin32();
        makcuWriteFailureDropsWithoutFallback();
        makcuEmptyPortDropsWithReadableEvent();
        makcuUnsupportedProtocolDropsWithReadableEvent();
        zeroMoveSendsNothing();
        configMappingForcesReservedV2ToAscii();
        mouseOutputConfigureMoveDrainOrderingSurvivesThreadSafetyGuard();
        controlLoopStartsAndStopsWithoutTarget();
    } catch (const std::exception& e) {
        std::cerr << "ControlRuntimeTests failed: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
