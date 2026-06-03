#pragma once
#include <QByteArray>
#include <QString>

class AsciiProtocol {
public:
    // --- Mouse control ---
    QByteArray buildMove(int dx, int dy, int segments = 1);
    QByteArray buildClick(int button, int count = 1, int delayMs = 0);
    QByteArray buildMouseButton(const QString &btn, int state); // btn: left/right/middle/side1/side2
    QByteArray buildWheel(int delta);
    QByteArray buildGetPos();
    QByteArray buildMo(int buttons, int x, int y, int wheel, int pan, int tilt);

    // --- System ---
    QByteArray buildVersion();
    QByteArray buildInfo();
    QByteArray buildBaud(int baud);
    QByteArray buildEcho(int enable);

    // --- Streaming ---
    QByteArray buildStreamStart(const QString &stream, int mode, int periodMs);
    QByteArray buildStreamStop(const QString &stream);

    // --- Parse response ---
    QString parseResponse(const QByteArray &raw);
};
