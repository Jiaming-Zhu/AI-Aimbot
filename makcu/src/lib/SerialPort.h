#pragma once
#include <QObject>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QStringList>

class SerialPort : public QObject {
    Q_OBJECT
public:
    explicit SerialPort(QObject *parent = nullptr);
    ~SerialPort();

    QStringList availablePorts() const;
    bool open(const QString &portName, int baudRate);
    void close();
    bool isOpen() const;
    bool send(const QByteArray &data);
    int baudRate() const;

signals:
    void dataReceived(const QByteArray &data);
    void errorOccurred(const QString &msg);
    void connected();
    void disconnected();

private:
    QSerialPort *m_port = nullptr;
};
