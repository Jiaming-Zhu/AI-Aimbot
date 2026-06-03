#include "MakcuClient.h"
#include "AsciiProtocol.h"
#include "V2Protocol.h"
#include <QDateTime>
#include <QString>

MakcuClient::MakcuClient(QObject *parent) : QObject(parent), m_serial(new SerialPort(this))
{
    connect(m_serial, &SerialPort::dataReceived, this, &MakcuClient::onDataReceived);
    connect(m_serial, &SerialPort::connected, this, &MakcuClient::connected);
    connect(m_serial, &SerialPort::disconnected, this, &MakcuClient::disconnected);
    connect(m_serial, &SerialPort::errorOccurred, this, &MakcuClient::onSerialError);
}

MakcuClient::~MakcuClient()
{
    disconnectFromDevice();
}

void MakcuClient::setProtocol(ProtocolType type) { m_protocol = type; }
ProtocolType MakcuClient::protocol() const { return m_protocol; }

bool MakcuClient::connectToDevice(const QString &port, int baudRate)
{
    return m_serial->open(port, baudRate);
}

void MakcuClient::disconnectFromDevice()
{
    m_serial->close();
}

bool MakcuClient::isConnected() const
{
    return m_serial->isOpen();
}

QStringList MakcuClient::ports() const
{
    return m_serial->availablePorts();
}

int MakcuClient::baudRate() const
{
    return m_serial->baudRate();
}

void MakcuClient::send(const QByteArray &data, const QString &desc)
{
    m_serial->send(data);
    logMessage(data, desc, true);
}

void MakcuClient::moveMouse(int dx, int dy)
{
    if (m_protocol == ProtocolType::Ascii) {
        auto data = AsciiProtocol::buildMove(dx, dy);
        send(data, QString(".move(%1,%2)").arg(dx).arg(dy));
    } else {
        auto data = V2Protocol::buildMove(dx, dy);
        send(data, QString("V2 move(%1,%2)").arg(dx).arg(dy));
    }
}

void MakcuClient::clickMouse(int button, int count)
{
    if (m_protocol == ProtocolType::Ascii) {
        auto data = AsciiProtocol::buildClick(button, count);
        send(data, QString(".click(%1,%2)").arg(button).arg(count));
    } else {
        auto data = V2Protocol::buildClick(button, count);
        send(data, QString("V2 click(%1,%2)").arg(button).arg(count));
    }
}

void MakcuClient::setMouseButton(const QString &btn, bool pressed)
{
    int state = pressed ? 1 : 0;
    if (m_protocol == ProtocolType::Ascii) {
        auto data = AsciiProtocol::buildMouseButton(btn, state);
        send(data, QString(".%1(%2)").arg(btn).arg(state));
    } else {
        MakcuCmd c;
        if (btn == "left") c = MakcuCmd::Left;
        else if (btn == "right") c = MakcuCmd::Right;
        else if (btn == "middle") c = MakcuCmd::Middle;
        else if (btn == "side1") c = MakcuCmd::Side1;
        else c = MakcuCmd::Side2;
        auto data = V2Protocol::buildMouseButton(c, state);
        send(data, QString("V2 %1(%2)").arg(btn).arg(state));
    }
}

void MakcuClient::scrollWheel(int delta)
{
    if (m_protocol == ProtocolType::Ascii) {
        auto data = AsciiProtocol::buildWheel(delta);
        send(data, QString(".wheel(%1)").arg(delta));
    } else {
        auto data = V2Protocol::buildWheel(delta);
        send(data, QString("V2 wheel(%1)").arg(delta));
    }
}

void MakcuClient::queryPosition()
{
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildGetPos(), ".getpos()");
    } else {
        send(V2Protocol::buildGetPos(), "V2 getpos");
    }
}

void MakcuClient::queryVersion()
{
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildVersion(), ".version()");
    } else {
        send(V2Protocol::buildVersion(), "V2 version");
    }
}

void MakcuClient::queryInfo()
{
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildInfo(), ".info()");
    } else {
        send(V2Protocol::buildInfo(), "V2 info");
    }
}

void MakcuClient::setBaudRate(int baud)
{
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildBaud(baud), QString(".baud(%1)").arg(baud));
    } else {
        send(V2Protocol::buildBaud(baud), QString("V2 baud(%1)").arg(baud));
    }
}

void MakcuClient::setEcho(bool enable)
{
    int val = enable ? 1 : 0;
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildEcho(val), QString(".echo(%1)").arg(val));
    } else {
        send(V2Protocol::buildEcho(val), QString("V2 echo(%1)").arg(val));
    }
}

void MakcuClient::startStream(const QString &stream, int mode, int periodMs)
{
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildStreamStart(stream, mode, periodMs),
             QString(".%1(%2,%3)").arg(stream).arg(mode).arg(periodMs));
    } else {
        MakcuCmd cmd;
        if (stream == "mouse") cmd = MakcuCmd::MouseStream;
        else if (stream == "axis") cmd = MakcuCmd::AxisStream;
        else cmd = MakcuCmd::ButtonsStream;
        send(V2Protocol::buildStreamStart(cmd, mode, periodMs),
             QString("V2 %1(%2,%3)").arg(stream).arg(mode).arg(periodMs));
    }
}

void MakcuClient::stopStream(const QString &stream)
{
    if (m_protocol == ProtocolType::Ascii) {
        send(AsciiProtocol::buildStreamStop(stream), QString(".%1(0)").arg(stream));
    } else {
        MakcuCmd cmd;
        if (stream == "mouse") cmd = MakcuCmd::MouseStream;
        else if (stream == "axis") cmd = MakcuCmd::AxisStream;
        else cmd = MakcuCmd::ButtonsStream;
        send(V2Protocol::buildStreamStop(cmd), QString("V2 %1 stop").arg(stream));
    }
}

void MakcuClient::sendRaw(const QByteArray &data)
{
    m_serial->send(data);
    logMessage(data, QString("RAW: ") + QString::fromUtf8(data.toHex(' ')), true);
}

void MakcuClient::sendRawCommand(const QString &text)
{
    QByteArray data;
    QString cmd = text.startsWith('.') ? text : ("." + text);
    data = (cmd + "\r\n").toUtf8();
    send(data, text);
}

void MakcuClient::onDataReceived(const QByteArray &data)
{
    QString text;
    if (m_protocol == ProtocolType::V2) {
        auto resp = V2Protocol::parseResponse(data);
        if (resp.valid) {
            text = QString("V2 cmd=0x%1 status=%2")
                .arg(resp.cmd, 2, 16, QChar('0'))
                .arg(resp.status == 0 ? "OK" : "FAIL");
        } else {
            text = QString::fromUtf8(data.toHex(' '));
        }
    } else {
        text = AsciiProtocol::parseResponse(data);
    }
    logMessage(data, text, false);
}

void MakcuClient::onSerialError(const QString &msg)
{
    emit errorOccurred(msg);
}

void MakcuClient::logMessage(const QByteArray &raw, const QString &text, bool isSend)
{
    MakcuMessage msg;
    msg.timestamp = QDateTime::currentDateTime();
    msg.isSend = isSend;
    msg.raw = raw;
    msg.text = text;
    emit messageLogged(msg);
}
