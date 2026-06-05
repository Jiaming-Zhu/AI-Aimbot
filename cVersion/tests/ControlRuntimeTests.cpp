#include "RuntimeArgs.h"
#include "AimbotControlEngine.h"
#include "Config.h"
#include "ConfigIO.h"
#include "ControlLoop.h"
#include "MouseOutput.h"
#include "OutputTiming.h"
#include "makcu/MakcuProtocol.h"

#include <atomic>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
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

template <typename Predicate>
bool waitUntil(Predicate predicate, int attempts = 200, int sleepMs = 1) {
    for (int i = 0; i < attempts; ++i) {
        if (predicate()) {
            return true;
        }
        Sleep(sleepMs);
    }
    return false;
}

bool traceRuntimeTests() {
    char value[2]{};
    return GetEnvironmentVariableA("CONTROL_RUNTIME_TEST_TRACE", value, sizeof(value)) > 0;
}

void runTest(const char* name, void (*test)()) {
    const bool trace = traceRuntimeTests();
    if (trace) {
        std::cerr << "RUN " << name << std::endl;
    }
    test();
    if (trace) {
        std::cerr << "OK  " << name << std::endl;
    }
}

#define RUN_TEST(fn) runTest(#fn, fn)

std::string readTextFile(const char* path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

void requireContains(const std::string& text, const std::string& needle, const char* message) {
    require(text.find(needle) != std::string::npos, message);
}

void requireDoesNotContain(const std::string& text, const std::string& needle, const char* message) {
    require(text.find(needle) == std::string::npos, message);
}

class FakeWin32MouseOutput : public IWin32MouseOutput {
public:
    void movePixels(int dx, int dy) override {
        moves.push_back({dx, dy});
        moveCount.fetch_add(1, std::memory_order_relaxed);
    }

    void setLeftButton(bool down) override {
        leftButtonStates.push_back(down ? 1 : 0);
        leftButtonCount.fetch_add(1, std::memory_order_relaxed);
    }

    std::atomic<int> moveCount{0};
    std::atomic<int> leftButtonCount{0};
    std::vector<std::pair<int, int>> moves;
    std::vector<int> leftButtonStates;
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
        writeCalls.fetch_add(1, std::memory_order_relaxed);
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
    std::atomic<int> writeCalls{0};
    int baud = 0;
    std::string port;
    std::vector<std::string> writes;
};

ControlTargetSnapshot activeAutoFireSnapshot(float targetX,
                                             float targetY,
                                             float deadzoneRadiusPx,
                                             std::uint64_t targetVersion) {
    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = targetX;
    snapshot.targetY = targetY;
    snapshot.deadzoneRadiusPx = deadzoneRadiusPx;
    snapshot.trackId = 42;
    snapshot.targetVersion = targetVersion;
    return snapshot;
}

ControlLoopConfig autoFireControlLoopConfig(int autoFireHotkey = 0x04) {
    ControlLoopConfig config;
    config.enabled = true;
    config.autoFireEnabled = true;
    config.autoFireHotkey = autoFireHotkey;
    config.outputTiming.targetTickMs = 2;
    config.outputTiming.minTickMs = 1;
    config.outputTiming.maxTickMs = 5;
    config.engine.pidKp = 1.0f;
    config.engine.pidKi = 0.0f;
    config.engine.pidKd = 0.0f;
    config.engine.pidMaxOutput = 96.0f;
    config.engine.aimSmoothness = 0;
    config.engine.bezierEnabled = false;
    return config;
}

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

void autoFireConfigDefaultsLoadsAndSaves() {
    GlobalConfig defaults;
    require(defaults.auto_fire_enabled, "auto fire should default enabled");
    require(defaults.auto_fire_hotkey == 0x04, "auto fire hotkey should default to middle mouse");

    const char* path = "control_runtime_auto_fire_config.ini";
    {
        std::ofstream file(path);
        file << "[AutoFire]\n";
        file << "auto_fire_enabled=0\n";
        file << "auto_fire_hotkey=5\n";
    }

    Config.auto_fire_enabled = true;
    Config.auto_fire_hotkey = 0x04;
    ConfigIO::Load(path);
    std::remove(path);

    require(!Config.auto_fire_enabled, "auto fire enabled flag should load");
    require(Config.auto_fire_hotkey == 5, "auto fire hotkey should load");

    Config.auto_fire_enabled = true;
    Config.auto_fire_hotkey = 0x04;
    require(ConfigIO::Save(path), "auto fire config save should succeed");
    const std::string text = readTextFile(path);
    std::remove(path);

    requireContains(text, "[AutoFire]", "saved config should include AutoFire section");
    requireContains(text, "auto_fire_enabled=1", "saved config should include auto fire enabled");
    requireContains(text, "auto_fire_hotkey=4", "saved config should include auto fire hotkey");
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

void configSaveOmitsDeprecatedMotionKeysButKeepsNewControls() {
    const char* path = "control_runtime_save_clean_config.ini";
    Config.aim_smoothness = 25;
    Config.bezier_curve_strength = 0.33f;
    Config.bezier_duration_ms = 99.0f;
    Config.bezier_replan_threshold = 77.0f;
    Config.motion_advanced_override_enabled = true;
    Config.motion_max_step_px = 6.0f;
    Config.motion_near_max_step_px = 2.5f;
    Config.motion_near_radius_px = 40.0f;
    Config.motion_max_speed_px_s = 1800.0f;
    Config.motion_max_accel_px_s2 = 24000.0f;
    Config.motion_steps = 12;
    Config.motion_replan_threshold_px = 35.0f;
    Config.motion_replan_blend = 0.35f;

    require(ConfigIO::Save(path), "config save should succeed");
    const std::string text = readTextFile(path);
    std::remove(path);

    requireContains(text, "aim_smoothness=25", "saved config should keep aim smoothness");
    requireContains(text, "bezier_curve_strength=", "saved config should keep Bezier curve strength");
    requireDoesNotContain(text, "bezier_duration_ms", "saved config should omit deprecated Bezier duration");
    requireDoesNotContain(text, "bezier_replan_threshold", "saved config should omit deprecated Bezier replan threshold");
    requireDoesNotContain(text, "motion_advanced_override_enabled", "saved config should omit deprecated motion override");
    requireDoesNotContain(text, "motion_max_step_px", "saved config should omit deprecated max step");
    requireDoesNotContain(text, "motion_near_max_step_px", "saved config should omit deprecated near max step");
    requireDoesNotContain(text, "motion_near_radius_px", "saved config should omit deprecated near radius");
    requireDoesNotContain(text, "motion_max_speed_px_s", "saved config should omit deprecated max speed");
    requireDoesNotContain(text, "motion_max_accel_px_s2", "saved config should omit deprecated max accel");
    requireDoesNotContain(text, "motion_steps", "saved config should omit deprecated motion steps");
    requireDoesNotContain(text, "motion_replan_threshold_px", "saved config should omit deprecated motion replan threshold");
    requireDoesNotContain(text, "motion_replan_blend", "saved config should omit deprecated motion replan blend");
    requireDoesNotContain(text, "toggle_menu_key", "saved config should omit deprecated in-game menu key");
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

void makcuAsciiLeftButtonBytesMatchDebugger() {
    auto down = MakcuProtocol::BuildAsciiLeftButton(true);
    auto up = MakcuProtocol::BuildAsciiLeftButton(false);
    require(std::string(down.begin(), down.end()) == "km.left(1)\r\n",
            "ASCII left-down bytes should match makcu debugger");
    require(std::string(up.begin(), up.end()) == "km.left(0)\r\n",
            "ASCII left-up bytes should match makcu debugger");
}

void makcuBuildLeftUnsupportedProtocolBuildsNoCommand() {
    auto data = MakcuProtocol::BuildLeftButton(MakcuProtocolType::V2Unsupported, true);
    require(data.empty(), "Unsupported V2 protocol should not build a left-button command");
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

void win32BackendSendsLeftButtonState() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Win32;
    router.configure(config);

    require(router.setLeftButton(true), "Win32 backend should report left-down success");
    require(router.setLeftButton(false), "Win32 backend should report left-up success");
    require(win32.leftButtonStates.size() == 2, "Win32 backend should send both left-button calls");
    require(win32.leftButtonStates[0] == 1, "Win32 backend should send left down");
    require(win32.leftButtonStates[1] == 0, "Win32 backend should send left up");
    require(serial.writeCalls == 0, "Win32 left button should not write serial data");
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

void makcuBackendSendsAsciiLeftButtonState() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM7";
    config.makcuBaud = 921600;
    config.makcuFallbackToWin32 = true;
    router.configure(config);

    require(router.setLeftButton(true), "MAKCU backend should report left-down serial success");
    require(router.setLeftButton(false), "MAKCU backend should report left-up serial success");
    require(serial.openCalls == 1, "MAKCU left button should lazy-open serial port once");
    require(serial.writes.size() == 2, "MAKCU left button should write both commands");
    require(serial.writes[0] == "km.left(1)\r\n", "MAKCU backend should send ASCII left-down command");
    require(serial.writes[1] == "km.left(0)\r\n", "MAKCU backend should send ASCII left-up command");
    require(win32.leftButtonStates.empty(), "MAKCU left-button success should not fall back to Win32");
}

void makcuLeftButtonWriteFailureDropsWithoutWin32Fallback() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    serial.writeSucceeds = false;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "COM9";
    config.makcuFallbackToWin32 = true;
    router.configure(config);

    require(!router.setLeftButton(true), "MAKCU left-button write failure should report failure");
    require(serial.writeCalls == 1, "MAKCU left-button write failure should try serial once");
    require(win32.leftButtonStates.empty(), "MAKCU left-button failure should not fall back to Win32");
    const auto events = router.drainEvents();
    require(containsEvent(events, "write failed"), "MAKCU left-button failure should emit a write-failed event");
    require(containsEvent(events, "dropped left button down"), "MAKCU left-button failure should emit a dropped event");
    require(!containsEvent(events, "fallback to Win32"), "MAKCU left-button failure should not emit fallback event");
}

void makcuLeftButtonEmptyPortDropsWithoutWin32Fallback() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig config;
    config.backend = MouseOutputBackend::Makcu;
    config.makcuPort = "";
    config.makcuFallbackToWin32 = true;
    router.configure(config);

    require(!router.setLeftButton(true), "MAKCU left-button empty port should report failure");
    require(serial.openCalls == 0, "MAKCU left-button empty port should not open serial");
    require(win32.leftButtonStates.empty(), "MAKCU left-button empty port should not fall back to Win32");
    const auto events = router.drainEvents();
    require(containsEvent(events, "port is not configured"), "MAKCU left-button empty port should emit readable error event");
    require(containsEvent(events, "dropped left button down"), "MAKCU left-button empty port should emit a dropped event");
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

void controlLoopAutoFirePressesOnceInsideDeadzoneAndReleasesOutside() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    loop.configure(autoFireControlLoopConfig());
    loop.setAutoFireHotkeyPressed(true);
    loop.publishTarget(activeAutoFireSnapshot(322.0f, 320.0f, 8.0f, 1001));
    loop.start();

    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 1;
            }),
            "auto fire should press left once when target is inside deadzone");
    const auto statsAfterPress = loop.stats();
    const int countAfterPress = win32.leftButtonCount.load(std::memory_order_relaxed);
    require(waitUntil([&]() {
                return loop.stats().ticks >= statsAfterPress.ticks + 3;
            }),
            "control loop should continue ticking after auto-fire press");
    require(win32.leftButtonCount.load(std::memory_order_relaxed) == countAfterPress,
            "auto fire should not repeat left-down while already held");

    loop.publishTarget(activeAutoFireSnapshot(380.0f, 320.0f, 8.0f, 1002));
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 2;
            }),
            "auto fire should release when target leaves deadzone");
    loop.stop();

    require(win32.leftButtonStates.size() == 2, "inside/outside transition should emit down then up");
    require(win32.leftButtonStates[0] == 1, "auto fire should press left inside deadzone");
    require(win32.leftButtonStates[1] == 0, "auto fire should release left outside deadzone");
}

void controlLoopAutoFireReleasesWhenTriggerHotkeyReleased() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    loop.configure(autoFireControlLoopConfig());
    loop.setAutoFireHotkeyPressed(true);
    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 2001));
    loop.start();

    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 1;
            }),
            "auto fire should press left before hotkey release");

    loop.setAutoFireHotkeyPressed(false);
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 2;
            }),
            "auto fire should release when trigger hotkey is released");
    loop.stop();

    require(win32.leftButtonStates.size() == 2, "hotkey release should emit one down and one up");
    require(win32.leftButtonStates[0] == 1, "auto fire should press left before trigger release");
    require(win32.leftButtonStates[1] == 0, "auto fire should release left after trigger release");
}

void controlLoopAutoFireReleasesOnInvalidSuppressedAndWindowLoss() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    loop.configure(autoFireControlLoopConfig());
    loop.setAutoFireHotkeyPressed(true);
    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 3001));
    loop.start();
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 1;
            }),
            "auto fire should press left before invalid snapshot");

    loop.publishTarget(ControlTargetSnapshot{});
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 2;
            }),
            "auto fire should release when there is no valid target");

    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 3002));
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 3;
            }),
            "auto fire should press again after a valid target returns");
    ControlTargetSnapshot suppressed = activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 3003);
    suppressed.suppressOutput = true;
    loop.publishTarget(suppressed);
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 4;
            }),
            "auto fire should release on suppressOutput");

    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 3004));
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 5;
            }),
            "auto fire should press again before window loss");
    ControlTargetSnapshot windowLost = activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 3005);
    windowLost.windowOk = false;
    loop.publishTarget(windowLost);
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 6;
            }),
            "auto fire should release when windowOk is false");
    loop.stop();

    require(win32.leftButtonStates == std::vector<int>({1, 0, 1, 0, 1, 0}),
            "invalid, suppressed, and window loss transitions should release held left button");
}

void controlLoopStopReleasesAutoFireButton() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    loop.configure(autoFireControlLoopConfig());
    loop.setAutoFireHotkeyPressed(true);
    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 4001));
    loop.start();
    require(waitUntil([&]() {
                return win32.leftButtonCount.load(std::memory_order_relaxed) >= 1;
            }),
            "auto fire should press left before stop");
    loop.stop();

    require(win32.leftButtonStates.size() == 2, "stop should release held auto-fire left button");
    require(win32.leftButtonStates[0] == 1, "auto fire should press left before stop");
    require(win32.leftButtonStates[1] == 0, "auto fire should release left during stop");
}

void controlLoopAutoFireDoesNotPressWhenHotkeyIsLeftButton() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    loop.configure(autoFireControlLoopConfig(VK_LBUTTON));
    loop.setAutoFireHotkeyPressed(true);
    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 5001));
    loop.start();
    require(waitUntil([&]() {
                return loop.stats().ticks >= 3;
            }),
            "control loop should tick while left-button hotkey is held");
    loop.stop();

    require(win32.leftButtonStates.empty(),
            "auto fire should not press left when the auto-fire hotkey is VK_LBUTTON");
}

void controlLoopAutoFireFailedMakcuDownStillAttemptsRelease() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    serial.writeSucceeds = false;
    MouseOutputRouter router(&win32, &serial);

    MouseOutputConfig outputConfig;
    outputConfig.backend = MouseOutputBackend::Makcu;
    outputConfig.makcuPort = "COM9";
    outputConfig.makcuFallbackToWin32 = true;
    router.configure(outputConfig);

    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);
    loop.configure(autoFireControlLoopConfig());
    loop.setAutoFireHotkeyPressed(true);
    loop.publishTarget(activeAutoFireSnapshot(320.0f, 320.0f, 8.0f, 6001));
    loop.start();

    require(waitUntil([&]() {
                return serial.writeCalls.load(std::memory_order_relaxed) >= 1;
            }),
            "auto fire should attempt MAKCU left down");
    const auto statsAfterDown = loop.stats();
    require(waitUntil([&]() {
                return loop.stats().ticks >= statsAfterDown.ticks + 3;
            }),
            "control loop should continue ticking after failed left down");
    require(serial.writeCalls.load(std::memory_order_relaxed) == 1,
            "failed left down should be treated as possibly held and not retried every tick");

    loop.publishTarget(activeAutoFireSnapshot(380.0f, 320.0f, 8.0f, 6002));
    require(waitUntil([&]() {
                return serial.writeCalls.load(std::memory_order_relaxed) >= 2;
            }),
            "auto fire should attempt left up after a failed left down when target leaves deadzone");
    loop.stop();

    require(serial.writes.size() >= 2, "MAKCU auto-fire test should record down and up writes");
    require(serial.writes[0] == "km.left(1)\r\n", "first auto-fire command should be left down");
    require(serial.writes[1] == "km.left(0)\r\n", "second auto-fire command should be left up");
    require(win32.leftButtonStates.empty(), "MAKCU left-button failure should not fall back to Win32");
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

void controlLoopConsumesVersionedPathWithoutRepeatingPidMove() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    ControlLoopConfig config;
    config.enabled = true;
    config.outputTiming.targetTickMs = 2;
    config.outputTiming.minTickMs = 1;
    config.outputTiming.maxTickMs = 10;
    config.engine.pidKp = 1.0f;
    config.engine.pidKi = 0.0f;
    config.engine.pidKd = 0.0f;
    config.engine.pidMaxOutput = 96.0f;
    config.engine.aimSmoothness = 20;
    config.engine.bezierEnabled = false;
    loop.configure(config);

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 416.0f;
    snapshot.targetY = 320.0f;
    snapshot.trackId = 3;
    snapshot.targetVersion = 77;

    loop.publishTarget(snapshot);
    loop.start();
    for (int i = 0; i < 100 && win32.moveCount.load(std::memory_order_relaxed) < 2; ++i) {
        Sleep(10);
    }
    loop.stop();

    int totalX = 0;
    int totalY = 0;
    for (const auto& move : win32.moves) {
        totalX += move.first;
        totalY += move.second;
    }

    require(win32.moves.size() > 1,
            "versioned multi-step control path should emit across multiple ticks");
    require(totalX > 20 && totalX <= 100,
            "same target version should not repeat the full PID move every tick");
    require(totalY == 0,
            "horizontal test target should not output vertical movement");

    const auto stats = loop.stats();
    require(stats.outputs == win32.moves.size(),
            "control loop stats should count emitted output ticks");
    require(stats.lastOutputOk,
            "Win32 output should be reported successful in control loop stats");
}

void controlLoopSuppressOutputDoesNotResetEnginePath() {
    FakeWin32MouseOutput win32;
    FakeMakcuSerialPort serial;
    MouseOutputRouter router(&win32, &serial);
    AimbotControlEngine engine;
    ControlLoop loop(&engine, &router);

    ControlLoopConfig config;
    config.enabled = true;
    config.outputTiming.targetTickMs = 10;
    config.outputTiming.minTickMs = 10;
    config.outputTiming.maxTickMs = 10;
    config.engine.pidKp = 0.1f;
    config.engine.pidKi = 10.0f;
    config.engine.pidKd = 0.0f;
    config.engine.pidMaxIntegral = 1000.0f;
    config.engine.pidMaxOutput = 1000.0f;
    config.engine.aimSmoothness = 0;
    config.engine.bezierEnabled = false;
    loop.configure(config);

    ControlTargetSnapshot snapshot;
    snapshot.valid = true;
    snapshot.aimingActive = true;
    snapshot.hotkeyPressed = true;
    snapshot.windowOk = true;
    snapshot.centerX = 320.0f;
    snapshot.centerY = 320.0f;
    snapshot.targetX = 420.0f;
    snapshot.targetY = 320.0f;
    snapshot.trackId = 9;
    snapshot.targetVersion = 901;

    loop.publishTarget(snapshot);
    loop.start();
    require(waitUntil([&]() {
                return win32.moveCount.load(std::memory_order_relaxed) >= 1;
            }),
            "control loop should emit the first versioned PID move before suppression");
    const int firstMoveX = win32.moves[0].first;
    require(firstMoveX > 0,
            "test setup should produce a positive first PID-integral move");

    ControlTargetSnapshot suppressed = snapshot;
    suppressed.suppressOutput = true;
    suppressed.targetVersion = snapshot.targetVersion;
    const auto statsBeforeSuppression = loop.stats();
    loop.publishTarget(suppressed);
    require(waitUntil([&]() {
                const auto stats = loop.stats();
                return stats.ticks > statsBeforeSuppression.ticks &&
                       stats.lastTrackId == suppressed.trackId &&
                       !stats.lastShouldOutput;
            }),
            "control loop should observe the suppressed snapshot without emitting output");
    const auto suppressedObservedStats = loop.stats();
    const int countAtSuppressedObservation = win32.moveCount.load(std::memory_order_relaxed);
    require(waitUntil([&]() {
                const auto stats = loop.stats();
                return stats.ticks >= suppressedObservedStats.ticks + 3 &&
                       stats.lastTrackId == suppressed.trackId &&
                       win32.moveCount.load(std::memory_order_relaxed) == countAtSuppressedObservation;
            }),
            "suppressOutput should pause mouse output while keeping the snapshot active");
    const int suppressedEndCount = win32.moveCount.load(std::memory_order_relaxed);

    ControlTargetSnapshot resumed = snapshot;
    resumed.targetVersion = snapshot.targetVersion + 1;
    loop.publishTarget(resumed);
    require(waitUntil([&]() {
                return win32.moveCount.load(std::memory_order_relaxed) > suppressedEndCount;
            }),
            "production-style new target version should resume output after suppression");
    loop.stop();

    require(win32.moves.size() > static_cast<size_t>(suppressedEndCount),
            "new production target version should resume output after suppression");
    require(static_cast<size_t>(suppressedEndCount) > 0,
            "test setup should have a first PID move to compare against");
    const int resumedMoveX = win32.moves[static_cast<size_t>(suppressedEndCount)].first;
    require(resumedMoveX > firstMoveX + 10,
            "suppressed snapshot should preserve PID state instead of resetting before production-style resume");
}

} // namespace

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

    try {
        RUN_TEST(namedArgumentsAreParsed);
        RUN_TEST(positionalModelStillWorks);
        RUN_TEST(controlOutputConfigLoadsMakcuValues);
        RUN_TEST(autoFireConfigDefaultsLoadsAndSaves);
        RUN_TEST(aimFilterModeLoadsAndNormalizes);
        RUN_TEST(debugTimingOutputConfigLoads);
        RUN_TEST(motionControlConfigLoads);
        RUN_TEST(configSaveOmitsDeprecatedMotionKeysButKeepsNewControls);
        RUN_TEST(outputTimingChoosesSafeTickFromSlowOutput);
        RUN_TEST(makcuAsciiMoveBytesMatchDebugger);
        RUN_TEST(makcuAsciiSegmentedMoveBytesMatchDebugger);
        RUN_TEST(makcuAsciiLeftButtonBytesMatchDebugger);
        RUN_TEST(makcuBuildLeftUnsupportedProtocolBuildsNoCommand);
        RUN_TEST(makcuUnsupportedProtocolBuildsNoCommand);
        RUN_TEST(win32BackendSendsWin32Move);
        RUN_TEST(win32BackendSendsLeftButtonState);
        RUN_TEST(makcuBackendSendsAsciiMove);
        RUN_TEST(makcuBackendSendsAsciiLeftButtonState);
        RUN_TEST(makcuLeftButtonWriteFailureDropsWithoutWin32Fallback);
        RUN_TEST(makcuLeftButtonEmptyPortDropsWithoutWin32Fallback);
        RUN_TEST(makcuConnectNowOpensConfiguredSerial);
        RUN_TEST(makcuWriteFailureFallsBackToWin32);
        RUN_TEST(makcuTestMoveDoesNotFallbackToWin32);
        RUN_TEST(makcuWriteFailureDropsWithoutFallback);
        RUN_TEST(makcuEmptyPortDropsWithReadableEvent);
        RUN_TEST(makcuUnsupportedProtocolDropsWithReadableEvent);
        RUN_TEST(zeroMoveSendsNothing);
        RUN_TEST(configMappingForcesReservedV2ToAscii);
        RUN_TEST(mouseOutputConfigureMoveDrainOrderingSurvivesThreadSafetyGuard);
        RUN_TEST(controlLoopAutoFirePressesOnceInsideDeadzoneAndReleasesOutside);
        RUN_TEST(controlLoopAutoFireReleasesWhenTriggerHotkeyReleased);
        RUN_TEST(controlLoopAutoFireReleasesOnInvalidSuppressedAndWindowLoss);
        RUN_TEST(controlLoopStopReleasesAutoFireButton);
        RUN_TEST(controlLoopAutoFireDoesNotPressWhenHotkeyIsLeftButton);
        RUN_TEST(controlLoopAutoFireFailedMakcuDownStillAttemptsRelease);
        RUN_TEST(controlLoopStartsAndStopsWithoutTarget);
        RUN_TEST(controlLoopConsumesVersionedPathWithoutRepeatingPidMove);
        RUN_TEST(controlLoopSuppressOutputDoesNotResetEnginePath);
    } catch (const std::exception& e) {
        std::cerr << "ControlRuntimeTests failed: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
