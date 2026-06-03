#pragma once
#include "Common.h"
#include "SerialPort.h"
#include <QObject>

class MakcuClient : public QObject {
    Q_OBJECT
public:
    explicit MakcuClient(QObject *parent = nullptr);
    ~MakcuClient();

    void setProtocol(ProtocolType type);
    ProtocolType protocol() const;

    bool connectToDevice(const QString &port, int baudRate = 115200);
    void disconnectFromDevice();
    bool isConnected() const;

    QStringList ports() const;

    void moveMouse(int dx, int dy);
    void clickMouse(int button, int count = 1);
    void setMouseButton(const QString &btn, bool pressed);
    void scrollWheel(int delta);
    void queryPosition();
    void queryVersion();
    void queryInfo();
    void setBaudRate(int baud);
    void setEcho(bool enable);

    void startStream(const QString &stream, int mode, int periodMs);
    void stopStream(const QString &stream);

    void sendRaw(const QByteArray &data);
    void sendRawCommand(const QString &text);

signals:
    void messageLogged(const MakcuMessage &msg);
    void streamDataReceived(const QString &stream, const QByteArray &data);
    void errorOccurred(const QString &msg);
    void connected();
    void disconnected();

private slots:
    void onDataReceived(const QByteArray &data);
    void onSerialError(const QString &msg);

private:
    void logSend(const QByteArray &data, const QString &text);
    void logRecv(const QByteArray &data, const QString &text);
    void send(const QByteArray &data, const QString &desc);

    SerialPort *m_serial;
    ProtocolType m_protocol = ProtocolType::Ascii;
};
