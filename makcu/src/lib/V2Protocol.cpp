#include "V2Protocol.h"
#include <cstring>

static void appendLE16(QByteArray &ba, uint16_t val)
{
    ba.append(static_cast<char>(val & 0xFF));
    ba.append(static_cast<char>((val >> 8) & 0xFF));
}

static void appendLE32(QByteArray &ba, uint32_t val)
{
    ba.append(static_cast<char>(val & 0xFF));
    ba.append(static_cast<char>((val >> 8) & 0xFF));
    ba.append(static_cast<char>((val >> 16) & 0xFF));
    ba.append(static_cast<char>((val >> 24) & 0xFF));
}

QByteArray V2Protocol::buildFrame(uint8_t cmd, const QByteArray &payload)
{
    QByteArray frame;
    frame.append('\x50');
    frame.append(static_cast<char>(cmd));
    int len = payload.size();
    frame.append(static_cast<char>(len & 0xFF));
    frame.append(static_cast<char>((len >> 8) & 0xFF));
    frame.append(payload);
    return frame;
}

QByteArray V2Protocol::buildMove(int16_t dx, int16_t dy, uint8_t segments)
{
    QByteArray payload;
    appendLE16(payload, static_cast<uint16_t>(dx));
    appendLE16(payload, static_cast<uint16_t>(dy));
    payload.append(static_cast<char>(segments));
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Move), payload);
}

QByteArray V2Protocol::buildClick(uint8_t button, uint8_t count, uint8_t delayMs)
{
    QByteArray payload;
    payload.append(static_cast<char>(button));
    payload.append(static_cast<char>(count));
    payload.append(static_cast<char>(delayMs));
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Click), payload);
}

QByteArray V2Protocol::buildMouseButton(uint8_t cmd, uint8_t state)
{
    QByteArray payload;
    payload.append(static_cast<char>(state));
    return buildFrame(cmd, payload);
}

QByteArray V2Protocol::buildWheel(int8_t delta)
{
    QByteArray payload;
    payload.append(static_cast<char>(delta));
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Wheel), payload);
}

QByteArray V2Protocol::buildGetPos()
{
    return buildFrame(static_cast<uint8_t>(MakcuCmd::GetPos));
}

QByteArray V2Protocol::buildVersion()
{
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Version));
}

QByteArray V2Protocol::buildInfo()
{
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Info));
}

QByteArray V2Protocol::buildBaud(uint32_t baud)
{
    QByteArray payload;
    appendLE32(payload, baud);
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Baud), payload);
}

QByteArray V2Protocol::buildEcho(uint8_t enable)
{
    QByteArray payload;
    payload.append(static_cast<char>(enable));
    return buildFrame(static_cast<uint8_t>(MakcuCmd::Echo), payload);
}

QByteArray V2Protocol::buildStreamStart(uint8_t cmd, uint8_t mode, uint8_t periodMs)
{
    QByteArray payload;
    payload.append(static_cast<char>(mode));
    payload.append(static_cast<char>(periodMs));
    return buildFrame(cmd, payload);
}

QByteArray V2Protocol::buildStreamStop(uint8_t cmd)
{
    QByteArray payload;
    payload.append('\x00');
    return buildFrame(cmd, payload);
}

V2Response V2Protocol::parseResponse(const QByteArray &raw)
{
    V2Response resp;
    if (raw.size() < 5 || static_cast<uint8_t>(raw[0]) != 0x50) {
        return resp;
    }
    resp.cmd = static_cast<uint8_t>(raw[1]);
    uint16_t len = static_cast<uint8_t>(raw[2]) | (static_cast<uint8_t>(raw[3]) << 8);
    if (raw.size() >= 5 + len) {
        resp.status = static_cast<uint8_t>(raw[4]);
        resp.payload = raw.mid(5, len > 0 ? len - 1 : 0);
        resp.valid = true;
    }
    return resp;
}
