#pragma once
#include <QWidget>
#include <QComboBox>
#include <QPushButton>
#include <QRadioButton>
#include <QCheckBox>
#include <QGroupBox>

class SerialPanel : public QWidget {
    Q_OBJECT
public:
    explicit SerialPanel(QWidget *parent = nullptr);

    QString selectedPort() const;
    int selectedBaudRate() const;
    int protocolType() const;       // 0=ASCII, 1=V2
    bool isStreamEnabled(const QString &stream) const;

    void setPorts(const QStringList &ports);
    void setConnected(bool connected);

signals:
    void connectRequested();
    void disconnectRequested();
    void streamToggleRequested(bool start);

private:
    QComboBox *m_portCombo;
    QComboBox *m_baudCombo;
    QPushButton *m_connectBtn;
    QPushButton *m_disconnectBtn;
    QRadioButton *m_asciiRadio;
    QRadioButton *m_v2Radio;
    QCheckBox *m_streamMouse;
    QCheckBox *m_streamAxis;
    QCheckBox *m_streamButtons;
    QPushButton *m_streamBtn;
};
