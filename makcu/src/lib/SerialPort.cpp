#include "SerialPort.h"
#include <QDebug>

SerialPort::SerialPort(QObject *parent) : QObject(parent) {}

SerialPort::~SerialPort()
{
    close();
}

QStringList SerialPort::availablePorts() const
{
    QStringList list;
    for (const auto &info : QSerialPortInfo::availablePorts()) {
        QString desc = info.portName();
        if (!info.description().isEmpty())
            desc += " (" + info.description() + ")";
        list.append(desc);
    }
    return list;
}

bool SerialPort::open(const QString &portName, int baudRate)
{
    close();
    m_port = new QSerialPort(this);

    m_port->setPortName(portName);
    m_port->setBaudRate(baudRate);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);

    bool ok = m_port->open(QIODevice::ReadWrite);
    if (!ok) {
        QString firstPart = portName.split(" ").first();
        if (firstPart != portName) {
            m_port->setPortName(firstPart);
            ok = m_port->open(QIODevice::ReadWrite);
        }
        if (!ok) {
            QString err = m_port->errorString();
            delete m_port;
            m_port = nullptr;
            emit errorOccurred(err);
            return false;
        }
    }

    connect(m_port, &QSerialPort::readyRead, this, [this]() {
        QByteArray data = m_port->readAll();
        emit dataReceived(data);
    });

    connect(m_port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError err) {
        if (err != QSerialPort::NoError) {
            emit errorOccurred(m_port->errorString());
        }
    });

    emit connected();
    return true;
}

void SerialPort::close()
{
    if (m_port) {
        if (m_port->isOpen()) {
            m_port->close();
            emit disconnected();
        }
        delete m_port;
        m_port = nullptr;
    }
}

bool SerialPort::isOpen() const
{
    return m_port && m_port->isOpen();
}

bool SerialPort::send(const QByteArray &data)
{
    if (m_port && m_port->isOpen()) {
        qint64 written = m_port->write(data);
        if (written == -1 || written < data.size()) {
            emit errorOccurred(m_port->errorString());
            return false;
        }
        return true;
    }
    emit errorOccurred("Port not open");
    return false;
}

int SerialPort::baudRate() const
{
    return m_port ? m_port->baudRate() : 0;
}
