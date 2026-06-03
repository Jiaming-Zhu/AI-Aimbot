#pragma once
#include "Common.h"
#include <QByteArray>
#include <cstdint>

struct V2Response {
    uint8_t cmd = 0;
    uint8_t status = 0;
    QByteArray payload;
    bool valid = false;
};

class V2Protocol {
public:
    static QByteArray buildFrame(uint8_t cmd, const QByteArray &payload = {});
    static QByteArray buildMove(int16_t dx, int16_t dy, uint8_t segments = 1);
    static QByteArray buildClick(uint8_t button, uint8_t count, uint8_t delayMs = 0);
    static QByteArray buildMouseButton(MakcuCmd cmd, uint8_t state);
    static QByteArray buildWheel(int8_t delta);
    static QByteArray buildGetPos();
    static QByteArray buildVersion();
    static QByteArray buildInfo();
    static QByteArray buildBaud(uint32_t baud);
    static QByteArray buildEcho(uint8_t enable);
    static QByteArray buildStreamStart(MakcuCmd cmd, uint8_t mode, uint8_t periodMs);
    static QByteArray buildStreamStop(MakcuCmd cmd);
    static V2Response parseResponse(const QByteArray &raw);
};
