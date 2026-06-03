#pragma once
#include <QByteArray>
#include <QString>

class AsciiProtocol {
public:
    // --- Mouse control ---
    static QByteArray buildMove(int dx, int dy, int segments = 1);
    static QByteArray buildClick(int button, int count = 1, int delayMs = 0);
    static QByteArray buildMouseButton(const QString &btn, int state); // btn: left/right/middle/side1/side2
    static QByteArray buildWheel(int delta);
    static QByteArray buildGetPos();
    static QByteArray buildMo(int buttons, int x, int y, int wheel, int pan, int tilt);

    // --- System ---
    static QByteArray buildVersion();
    static QByteArray buildInfo();
    static QByteArray buildBaud(int baud);
    static QByteArray buildEcho(int enable);

    // --- Streaming ---
    static QByteArray buildStreamStart(const QString &stream, int mode, int periodMs);
    static QByteArray buildStreamStop(const QString &stream);

    // --- Parse response ---
    static QString parseResponse(const QByteArray &raw);
};
