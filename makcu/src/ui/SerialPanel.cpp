#include "SerialPanel.h"
#include <QVBoxLayout>
#include <QLabel>

SerialPanel::SerialPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);

    layout->addWidget(new QLabel("串口:"));
    m_portCombo = new QComboBox;
    m_portCombo->setEditable(true);
    layout->addWidget(m_portCombo);

    layout->addWidget(new QLabel("波特率:"));
    m_baudCombo = new QComboBox;
    m_baudCombo->addItems({"115200", "921600", "1000000", "2000000", "4000000"});
    m_baudCombo->setEditable(true);
    layout->addWidget(m_baudCombo);

    m_connectBtn = new QPushButton("连接");
    m_disconnectBtn = new QPushButton("断开");
    m_disconnectBtn->setEnabled(false);
    layout->addWidget(m_connectBtn);
    layout->addWidget(m_disconnectBtn);

    connect(m_connectBtn, &QPushButton::clicked, this, &SerialPanel::connectRequested);
    connect(m_disconnectBtn, &QPushButton::clicked, this, &SerialPanel::disconnectRequested);

    auto *protoGroup = new QGroupBox("协议");
    auto *protoLayout = new QVBoxLayout(protoGroup);
    m_asciiRadio = new QRadioButton("ASCII");
    m_v2Radio = new QRadioButton("V2 二进制");
    m_asciiRadio->setChecked(true);
    protoLayout->addWidget(m_asciiRadio);
    protoLayout->addWidget(m_v2Radio);
    layout->addWidget(protoGroup);

    auto *streamGroup = new QGroupBox("流式输出");
    auto *streamLayout = new QVBoxLayout(streamGroup);
    m_streamMouse = new QCheckBox("mouse");
    m_streamAxis = new QCheckBox("axis");
    m_streamButtons = new QCheckBox("buttons");
    streamLayout->addWidget(m_streamMouse);
    streamLayout->addWidget(m_streamAxis);
    streamLayout->addWidget(m_streamButtons);
    layout->addWidget(streamGroup);

    m_streamBtn = new QPushButton("开启流式");
    connect(m_streamBtn, &QPushButton::clicked, this, [this]() {
        bool any = m_streamMouse->isChecked() || m_streamAxis->isChecked() || m_streamButtons->isChecked();
        if (any) {
            if (m_streamBtn->text() == "开启流式") {
                emit streamToggleRequested(true);
                m_streamBtn->setText("停止流式");
            } else {
                emit streamToggleRequested(false);
                m_streamBtn->setText("开启流式");
            }
        }
    });
    streamLayout->addWidget(m_streamBtn);

    layout->addStretch();
}

QString SerialPanel::selectedPort() const { return m_portCombo->currentText(); }
int SerialPanel::selectedBaudRate() const { return m_baudCombo->currentText().toInt(); }
int SerialPanel::protocolType() const { return m_v2Radio->isChecked() ? 1 : 0; }

bool SerialPanel::isStreamEnabled(const QString &stream) const
{
    if (stream == "mouse") return m_streamMouse->isChecked();
    if (stream == "axis") return m_streamAxis->isChecked();
    if (stream == "buttons") return m_streamButtons->isChecked();
    return false;
}

void SerialPanel::setPorts(const QStringList &ports)
{
    m_portCombo->clear();
    m_portCombo->addItems(ports);
}

void SerialPanel::setConnected(bool connected)
{
    m_connectBtn->setEnabled(!connected);
    m_disconnectBtn->setEnabled(connected);
    m_portCombo->setEnabled(!connected);
    m_baudCombo->setEnabled(!connected);
}
