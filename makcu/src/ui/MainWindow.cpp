#include "MainWindow.h"
#include <QDockWidget>
#include <QSplitter>
#include <QStatusBar>
#include <QMessageBox>
#include <QKeyEvent>
#include <QTimer>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("MAKCU Debugger");
    resize(900, 650);

    m_client = new MakcuClient(this);
    connect(m_client, &MakcuClient::connected, this, &MainWindow::onConnected);
    connect(m_client, &MakcuClient::disconnected, this, &MainWindow::onDisconnected);
    connect(m_client, &MakcuClient::errorOccurred, this, &MainWindow::onError);

    auto *serialDock = new QDockWidget("串口设置", this);
    m_serialPanel = new SerialPanel;
    serialDock->setWidget(m_serialPanel);
    serialDock->setFeatures(QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::LeftDockWidgetArea, serialDock);

    connect(m_serialPanel, &SerialPanel::connectRequested, this, &MainWindow::onConnect);
    connect(m_serialPanel, &SerialPanel::disconnectRequested, this, &MainWindow::onDisconnect);
    connect(m_serialPanel, &SerialPanel::streamToggleRequested, this, &MainWindow::onStreamToggle);

    auto *consolePanel = new ConsolePanel;

    m_mousePanel = new MousePanel;

    auto *splitter = new QSplitter(Qt::Vertical);
    splitter->addWidget(consolePanel);
    splitter->addWidget(m_mousePanel);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    setCentralWidget(splitter);

    auto *logDock = new QDockWidget("日志", this);
    auto *logPanel = new LogPanel;
    logDock->setWidget(logPanel);
    addDockWidget(Qt::BottomDockWidgetArea, logDock);

    connect(m_client, &MakcuClient::messageLogged, logPanel, &LogPanel::appendMessage);
    connect(m_client, &MakcuClient::messageLogged, consolePanel, &ConsolePanel::appendMessage);
    connect(m_client, &MakcuClient::messageLogged, this, [this](const MakcuMessage &msg) {
        if (msg.isSend) m_txCount++; else m_rxCount++;
        updateStatusBar();
    });
    connect(consolePanel, &ConsolePanel::sendCommand, m_client, &MakcuClient::sendRawCommand);
    connect(consolePanel, &ConsolePanel::sendRawData, this, [this](const QByteArray &d) {
        m_client->sendRaw(d);
    });

    statusBar()->showMessage("未连接");

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::refreshPorts);
    timer->start(1000);
    refreshPorts();
}

MainWindow::~MainWindow() {}

void MainWindow::refreshPorts()
{
    QString current = m_serialPanel->selectedPort();
    QStringList ports = m_client->ports();
    if (ports.isEmpty()) return;
    if (m_serialPanel) {
        // 只在列表变化时更新，避免破坏用户手动输入
        int idx = m_serialPanel->selectedPort() == current ? 0 : -1;
        m_serialPanel->setPorts(ports);
    }
}

void MainWindow::onConnect()
{
    int baud = m_serialPanel->selectedBaudRate();
    if (baud <= 0) {
        QMessageBox::warning(this, "无效参数", "请选择有效的波特率");
        return;
    }
    QString port = m_serialPanel->selectedPort();
    ProtocolType proto = m_serialPanel->protocolType() == 0 ? ProtocolType::Ascii : ProtocolType::V2;
    m_client->setProtocol(proto);
    if (!m_client->connectToDevice(port, baud)) {
        QMessageBox::warning(this, "连接失败", "无法打开串口: " + port);
    }
}

void MainWindow::onDisconnect()
{
    m_client->disconnectFromDevice();
}

void MainWindow::onConnected()
{
    m_serialPanel->setConnected(true);
    updateStatusBar();
}

void MainWindow::onDisconnected()
{
    m_serialPanel->setConnected(false);
    updateStatusBar();
}

void MainWindow::onError(const QString &msg)
{
    statusBar()->showMessage("错误: " + msg, 5000);
}

void MainWindow::onStreamToggle(bool start)
{
    QStringList streams = {"mouse", "axis", "buttons"};
    for (const auto &s : streams) {
        if (m_serialPanel->isStreamEnabled(s)) {
            if (start) m_client->startStream(s, 1, 1);
            else m_client->stopStream(s);
        }
    }
}

void MainWindow::updateStatusBar()
{
    if (m_client->isConnected()) {
        statusBar()->showMessage(QString("已连接 | %1 | %2 | TX:%3 RX:%4")
            .arg(m_client->baudRate())
            .arg(m_client->protocol() == ProtocolType::Ascii ? "ASCII" : "V2")
            .arg(m_txCount).arg(m_rxCount));
    } else {
        statusBar()->showMessage("未连接");
    }
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    int key = event->key();
    m_pressedKeys.insert(key);

    bool shift = (event->modifiers() & Qt::ShiftModifier);
    bool ctrl = (event->modifiers() & Qt::ControlModifier);
    int step = m_mousePanel ? m_mousePanel->stepSize() : 10;

    if (ctrl) {
        switch (key) {
        case Qt::Key_Up:    m_client->scrollWheel(1);   break;
        case Qt::Key_Down:  m_client->scrollWheel(-1);  break;
        case Qt::Key_G:     m_client->queryPosition();  break;
        default: break;
        }
        return;
    }

    switch (key) {
    case Qt::Key_Up:    m_client->moveMouse(0, -step);  break;
    case Qt::Key_Down:  m_client->moveMouse(0, step);   break;
    case Qt::Key_Left:  m_client->moveMouse(-step, 0);  break;
    case Qt::Key_Right: m_client->moveMouse(step, 0);   break;
    case Qt::Key_F1:
        if (shift) m_client->clickMouse(1);
        else { m_client->setMouseButton("left", true); m_fKeysPressed[0] = true; }
        break;
    case Qt::Key_F2:
        if (shift) m_client->clickMouse(2);
        else { m_client->setMouseButton("right", true); m_fKeysPressed[1] = true; }
        break;
    case Qt::Key_F3:
        if (shift) m_client->clickMouse(3);
        else { m_client->setMouseButton("middle", true); m_fKeysPressed[2] = true; }
        break;
    case Qt::Key_F4:
        if (shift) m_client->clickMouse(4);
        else { m_client->setMouseButton("side1", true); m_fKeysPressed[3] = true; }
        break;
    case Qt::Key_F5:
        if (shift) m_client->clickMouse(5);
        else { m_client->setMouseButton("side2", true); m_fKeysPressed[4] = true; }
        break;
    default:
        QMainWindow::keyPressEvent(event);
    }
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    int key = event->key();
    m_pressedKeys.remove(key);

    static const char *buttons[] = {"left", "right", "middle", "side1", "side2"};
    switch (key) {
    case Qt::Key_F1: m_client->setMouseButton("left", false);   m_fKeysPressed[0] = false; break;
    case Qt::Key_F2: m_client->setMouseButton("right", false);  m_fKeysPressed[1] = false; break;
    case Qt::Key_F3: m_client->setMouseButton("middle", false); m_fKeysPressed[2] = false; break;
    case Qt::Key_F4: m_client->setMouseButton("side1", false);  m_fKeysPressed[3] = false; break;
    case Qt::Key_F5: m_client->setMouseButton("side2", false);  m_fKeysPressed[4] = false; break;
    default:
        QMainWindow::keyReleaseEvent(event);
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    for (int i = 0; i < 5; ++i) {
        if (m_fKeysPressed[i]) {
            static const char *btns[] = {"left", "right", "middle", "side1", "side2"};
            m_client->setMouseButton(btns[i], false);
        }
    }
    m_client->disconnectFromDevice();
    QMainWindow::closeEvent(event);
}
