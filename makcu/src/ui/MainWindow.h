#pragma once
#include <QMainWindow>
#include <QCloseEvent>
#include <QSet>
#include "MakcuClient.h"
#include "SerialPanel.h"
#include "ConsolePanel.h"
#include "MousePanel.h"
#include "LogPanel.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onConnect();
    void onDisconnect();
    void onConnected();
    void onDisconnected();
    void onError(const QString &msg);
    void onStreamToggle(bool start);

private:
    void refreshPorts();
    void updateStatusBar();

    MakcuClient *m_client;
    SerialPanel *m_serialPanel;
    MousePanel *m_mousePanel = nullptr;
    QSet<int> m_pressedKeys;
    bool m_fKeysPressed[5] = {};
    int m_txCount = 0;
    int m_rxCount = 0;
};
