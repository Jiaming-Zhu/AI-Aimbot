#pragma once
#include <QDateTime>
#include <QString>
#include <QByteArray>
#include <cstdint>

enum class MakcuCmd : uint8_t {
    // Mouse
    Move = 0x0D, Click = 0x04, Left = 0x08, Right = 0x11, Middle = 0x0A,
    Side1 = 0x12, Side2 = 0x13, Wheel = 0x18, GetPos = 0x05,
    Mo = 0x0B, Moveto = 0x0E, Silent = 0x14, Turbo = 0x17,
    Lock = 0x09, Catch = 0x03, RemapButton = 0x10, RemapAxis = 0x19,
    InvertX = 0x06, InvertY = 0x07, SwapXY = 0x15,
    Pan = 0x0F, Tilt = 0x16,
    // Streaming
    AxisStream = 0x01, ButtonsStream = 0x02, MouseStream = 0x0C,
    KbStream = 0xA5,
    // Keyboard
    KeyDown = 0xA2, KeyUp = 0xAA, KeyPress = 0xA7,
    IsDown = 0xA4, String_ = 0xA9, KeyMask = 0xA6, KeyRemap = 0xA8,
    KbInit = 0xA3, KbDisable = 0xA1,
    // System
    Baud = 0xB1, Bypass = 0xB2, Device = 0xB3, Echo = 0xB4,
    Fault = 0xB5, HS = 0xB7, Info = 0xB8, Led = 0xB9,
    Log_ = 0xBA, Reboot = 0xBB, Release = 0xBC, Screen = 0xBD,
    Serial_ = 0xBE, Version = 0xBF,
};

enum class ProtocolType { Ascii, V2 };

struct MakcuMessage {
    QDateTime timestamp;
    bool isSend;       // true=send, false=receive
    QByteArray raw;
    QString text;
};

Q_DECLARE_METATYPE(MakcuMessage)
