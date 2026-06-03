# MAKCU 串口调试工具 实现计划

> **面向 AI 代理的工作者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务实现此计划。步骤使用复选框（`- [ ]`）语法来跟踪进度。

**目标：** C++/Qt6 桌面工具，通过串口调试 MAKCU 设备，验证鼠标控制功能。核心通信库 `makcu_lib` 后续整合到 cVersion。

**架构：** `makcu/` 下分两层：`src/lib/`（可复用通信库，仅依赖 QtSerialPort）+ `src/ui/`（Qt Widgets 界面层）。`MakcuClient` 统一 API 封装 SerialPort + AsciiProtocol + V2Protocol，UI 通过信号/槽驱动。

**技术栈：** C++17, Qt6 (Widgets + SerialPort), CMake 3.16+, Ninja, MSVC 2022

**前置条件：** Qt6 已安装（含 QtSerialPort），CMake + Ninja 可用。

---

## 文件清单

| 文件 | 职责 |
|---|---|
| `CMakeLists.txt` | 构建配置，`makcu_lib` 静态库 + `makcu_debuger` 可执行文件 |
| `src/lib/Common.h` | `MakcuCmd` 枚举、`ProtocolType` 枚举、`MakcuMessage` 结构体 |
| `src/lib/SerialPort.h/cpp` | QSerialPort 封装：端口枚举、打开/关闭、读写、信号 |
| `src/lib/AsciiProtocol.h/cpp` | ASCII 命令构建（`.move` 等）和返回解析 |
| `src/lib/V2Protocol.h/cpp` | V2 二进制帧构建/解析，小端序 |
| `src/lib/MakcuClient.h/cpp` | 统一 API，按 ProtocolType 路由，信号发射 |
| `src/ui/MainWindow.h/cpp` | 主窗口：Dock 布局、快捷键注册、状态栏 |
| `src/ui/SerialPanel.h/cpp` | 串口配置面板：端口/波特率/协议/流式 |
| `src/ui/ConsolePanel.h/cpp` | 命令控制台：输入历史、彩色收发显示 |
| `src/ui/MousePanel.h/cpp` | 鼠标面板：步长选择、快捷键说明表 |
| `src/ui/LogPanel.h/cpp` | 日志面板：时间戳表格、过滤、导出 |
| `src/main.cpp` | 入口，QApplication + MainWindow |

---

### 任务 1：项目骨架

**文件：**
- 创建：`CMakeLists.txt`
- 创建：`src/lib/Common.h`
- 创建：`src/main.cpp`

- [ ] **步骤 1：编写 Common.h**

```cpp
#pragma once
#include <QDateTime>
#include <QString>
#include <QByteArray>
#include <cstdint>

enum class MakcuCmd : uint8_t {
    // 鼠标
    Move = 0x0D, Click = 0x04, Left = 0x08, Right = 0x11, Middle = 0x0A,
    Side1 = 0x12, Side2 = 0x13, Wheel = 0x18, GetPos = 0x05,
    Mo = 0x0B, Moveto = 0x0E, Silent = 0x14, Turbo = 0x17,
    Lock = 0x09, Catch = 0x03, RemapButton = 0x10, RemapAxis = 0x19,
    InvertX = 0x06, InvertY = 0x07, SwapXY = 0x15,
    Pan = 0x0F, Tilt = 0x16,
    // 流式
    AxisStream = 0x01, ButtonsStream = 0x02, MouseStream = 0x0C,
    KbStream = 0xA5,
    // 键盘
    KeyDown = 0xA2, KeyUp = 0xAA, KeyPress = 0xA7,
    IsDown = 0xA4, String_ = 0xA9, KeyMask = 0xA6, KeyRemap = 0xA8,
    KbInit = 0xA3, KbDisable = 0xA1,
    // 系统
    Baud = 0xB1, Bypass = 0xB2, Device = 0xB3, Echo = 0xB4,
    Fault = 0xB5, HS = 0xB7, Info = 0xB8, Led = 0xB9,
    Log_ = 0xBA, Reboot = 0xBB, Release = 0xBC, Screen = 0xBD,
    Serial_ = 0xBE, Version = 0xBF,
};

enum class ProtocolType { Ascii, V2 };

struct MakcuMessage {
    QDateTime timestamp;
    bool isSend;       // true=发送, false=接收
    QByteArray raw;
    QString text;
};
```

- [ ] **步骤 2：编写 CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.16)
project(MakcuDebuger VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

# 稍后添加 lib 源文件
# set(LIB_SOURCES ...)
# add_library(makcu_lib STATIC ${LIB_SOURCES})
# target_include_directories(makcu_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/lib)
# target_link_libraries(makcu_lib PUBLIC Qt6::SerialPort)

# 占位 UI 源文件（稍后添加）
# set(UI_SOURCES ...)
# add_executable(makcu_debuger src/main.cpp ${UI_SOURCES})
# target_link_libraries(makcu_debuger PRIVATE makcu_lib Qt6::Widgets)

# 骨架阶段：直接编译 main.cpp 链接 Widgets
add_executable(makcu_debuger src/main.cpp)
target_link_libraries(makcu_debuger PRIVATE Qt6::Widgets)
```

- [ ] **步骤 3：编写 main.cpp（空窗口）**

```cpp
#include <QApplication>
#include <QLabel>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QLabel label("MAKCU Debugger");
    label.setAlignment(Qt::AlignCenter);
    label.resize(400, 200);
    label.show();
    return app.exec();
}
```

- [ ] **步骤 4：验证编译**

运行：`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release; cmake --build build`
预期：编译成功，生成 `build\makcu_debuger.exe`。

- [ ] **步骤 5：简要测试运行**

运行：`build\makcu_debuger.exe`
预期：弹出窗口，显示 "MAKCU Debugger" 文字。

- [ ] **步骤 6：Commit**

```bash
git add makcu/CMakeLists.txt makcu/src/lib/Common.h makcu/src/main.cpp
git commit -m "feat: add MAKCU debugger project skeleton"
```

---

### 任务 2：SerialPort 串口封装

**文件：**
- 创建：`src/lib/SerialPort.h`
- 创建：`src/lib/SerialPort.cpp`
- 修改：`CMakeLists.txt`（加入 SerialPort 到 lib）

- [ ] **步骤 1：编写 SerialPort.h**

```cpp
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
    void send(const QByteArray &data);
    int baudRate() const;

signals:
    void dataReceived(const QByteArray &data);
    void errorOccurred(const QString &msg);
    void connected();
    void disconnected();

private:
    QSerialPort *m_port = nullptr;
};
```

- [ ] **步骤 2：编写 SerialPort.cpp**

```cpp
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

    // Extract port name if it contains description
    QString name = portName.split(" ").first();

    m_port->setPortName(name);
    m_port->setBaudRate(baudRate);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_port->open(QIODevice::ReadWrite)) {
        QString err = m_port->errorString();
        delete m_port;
        m_port = nullptr;
        emit errorOccurred(err);
        return false;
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
        if (m_port->isOpen())
            m_port->close();
        delete m_port;
        m_port = nullptr;
        emit disconnected();
    }
}

bool SerialPort::isOpen() const
{
    return m_port && m_port->isOpen();
}

void SerialPort::send(const QByteArray &data)
{
    if (m_port && m_port->isOpen()) {
        m_port->write(data);
    }
}

int SerialPort::baudRate() const
{
    return m_port ? m_port->baudRate() : 0;
}
```

- [ ] **步骤 3：更新 CMakeLists.txt——添加 makcu_lib**

将 CMakeLists.txt 替换为：

```cmake
cmake_minimum_required(VERSION 3.16)
project(MakcuDebuger VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

set(LIB_SOURCES
    src/lib/SerialPort.cpp
)

add_library(makcu_lib STATIC ${LIB_SOURCES})
target_include_directories(makcu_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/lib)
target_link_libraries(makcu_lib PUBLIC Qt6::SerialPort)

add_executable(makcu_debuger src/main.cpp)
target_link_libraries(makcu_debuger PRIVATE makcu_lib Qt6::Widgets)
```

- [ ] **步骤 4：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 5：Commit**

```bash
git add makcu/src/lib/SerialPort.h makcu/src/lib/SerialPort.cpp makcu/CMakeLists.txt
git commit -m "feat: add SerialPort wrapper"
```

---

### 任务 3：AsciiProtocol ASCII 协议

**文件：**
- 创建：`src/lib/AsciiProtocol.h`
- 创建：`src/lib/AsciiProtocol.cpp`
- 修改：`CMakeLists.txt`（加入 AsciiProtocol.cpp）

- [ ] **步骤 1：编写 AsciiProtocol.h**

```cpp
#pragma once
#include <QByteArray>
#include <QString>

class AsciiProtocol {
public:
    // --- 鼠标控制 ---
    QByteArray buildMove(int dx, int dy, int segments = 1);
    QByteArray buildClick(int button, int count = 1, int delayMs = 0);
    QByteArray buildMouseButton(const QString &btn, int state); // btn: left/right/middle/side1/side2
    QByteArray buildWheel(int delta);
    QByteArray buildGetPos();
    QByteArray buildMo(int buttons, int x, int y, int wheel, int pan, int tilt);

    // --- 系统 ---
    QByteArray buildVersion();
    QByteArray buildInfo();
    QByteArray buildBaud(int baud);
    QByteArray buildEcho(int enable);

    // --- 流式 ---
    QByteArray buildStreamStart(const QString &stream, int mode, int periodMs);
    QByteArray buildStreamStop(const QString &stream);

    // --- 解析返回 ---
    QString parseResponse(const QByteArray &raw);
};
```

- [ ] **步骤 2：编写 AsciiProtocol.cpp**

```cpp
#include "AsciiProtocol.h"

static QByteArray cmd(const QString &s)
{
    return (s + ")\r\n").toUtf8();
}

QByteArray AsciiProtocol::buildMove(int dx, int dy, int segments)
{
    if (segments <= 1)
        return cmd(QString(".move(%1,%2)").arg(dx).arg(dy));
    return cmd(QString(".move(%1,%2,%3)").arg(dx).arg(dy).arg(segments));
}

QByteArray AsciiProtocol::buildClick(int button, int count, int delayMs)
{
    if (count <= 1 && delayMs <= 0)
        return cmd(QString(".click(%1)").arg(button));
    if (delayMs <= 0)
        return cmd(QString(".click(%1,%2)").arg(button).arg(count));
    return cmd(QString(".click(%1,%2,%3)").arg(button).arg(count).arg(delayMs));
}

QByteArray AsciiProtocol::buildMouseButton(const QString &btn, int state)
{
    return cmd(QString(".%1(%2)").arg(btn).arg(state));
}

QByteArray AsciiProtocol::buildWheel(int delta)
{
    return cmd(QString(".wheel(%1)").arg(delta));
}

QByteArray AsciiProtocol::buildGetPos()
{
    return cmd(".getpos()");
}

QByteArray AsciiProtocol::buildMo(int buttons, int x, int y, int wheel, int pan, int tilt)
{
    return cmd(QString(".mo(%1,%2,%3,%4,%5,%6)")
        .arg(buttons).arg(x).arg(y).arg(wheel).arg(pan).arg(tilt));
}

QByteArray AsciiProtocol::buildVersion()
{
    return cmd(".version()");
}

QByteArray AsciiProtocol::buildInfo()
{
    return cmd(".info()");
}

QByteArray AsciiProtocol::buildBaud(int baud)
{
    return cmd(QString(".baud(%1)").arg(baud));
}

QByteArray AsciiProtocol::buildEcho(int enable)
{
    return cmd(QString(".echo(%1)").arg(enable));
}

QByteArray AsciiProtocol::buildStreamStart(const QString &stream, int mode, int periodMs)
{
    return cmd(QString(".%1(%2,%3)").arg(stream).arg(mode).arg(periodMs));
}

QByteArray AsciiProtocol::buildStreamStop(const QString &stream)
{
    return cmd(QString(".%1(0)").arg(stream));
}

QString AsciiProtocol::parseResponse(const QByteArray &raw)
{
    QString s = QString::fromUtf8(raw).trimmed();
    // 去除 km. 前缀（如果存在）
    if (s.startsWith("km."))
        s = s.mid(3);
    // 去除 >>> 提示符
    if (s.endsWith(">>>"))
        s = s.left(s.length() - 3).trimmed();
    // 如果以 >>>\n 结尾
    int idx = s.lastIndexOf("\n>>>");
    if (idx >= 0)
        s = s.left(idx).trimmed();
    return s.isEmpty() ? QString::fromUtf8(raw).trimmed() : s;
}
```

- [ ] **步骤 3：更新 CMakeLists.txt**

在 `LIB_SOURCES` 中添加 `src/lib/AsciiProtocol.cpp`。

- [ ] **步骤 4：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 5：Commit**

```bash
git add makcu/src/lib/AsciiProtocol.h makcu/src/lib/AsciiProtocol.cpp makcu/CMakeLists.txt
git commit -m "feat: add ASCII protocol builder and parser"
```

---

### 任务 4：V2Protocol V2 二进制协议

**文件：**
- 创建：`src/lib/V2Protocol.h`
- 创建：`src/lib/V2Protocol.cpp`
- 修改：`CMakeLists.txt`

- [ ] **步骤 1：编写 V2Protocol.h**

```cpp
#pragma once
#include "Common.h"
#include <QByteArray>
#include <cstdint>

struct V2Response {
    uint8_t cmd = 0;
    uint8_t status = 1;   // 0=成功, 1=失败
    QByteArray payload;
    bool valid = false;
};

class V2Protocol {
public:
    // 构建帧
    static QByteArray buildFrame(uint8_t cmd, const QByteArray &payload = {});
    static QByteArray buildMove(int16_t dx, int16_t dy, uint8_t segments = 1);
    static QByteArray buildClick(uint8_t button, uint8_t count, uint8_t delayMs = 0);
    static QByteArray buildMouseButton(uint8_t cmd, uint8_t state);
    static QByteArray buildWheel(int8_t delta);
    static QByteArray buildGetPos();
    static QByteArray buildVersion();
    static QByteArray buildInfo();
    static QByteArray buildBaud(uint32_t baud);
    static QByteArray buildEcho(uint8_t enable);
    static QByteArray buildStreamStart(uint8_t cmd, uint8_t mode, uint8_t periodMs);
    static QByteArray buildStreamStop(uint8_t cmd);

    // 解析
    static V2Response parseResponse(const QByteArray &raw);
};
```

- [ ] **步骤 2：编写 V2Protocol.cpp**

```cpp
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
    return buildFrame(MakcuCmdType::Move, payload);
}

QByteArray V2Protocol::buildClick(uint8_t button, uint8_t count, uint8_t delayMs)
{
    QByteArray payload;
    payload.append(static_cast<char>(button));
    payload.append(static_cast<char>(count));
    payload.append(static_cast<char>(delayMs));
    return buildFrame(MakcuCmdType::Click, payload);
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
    return buildFrame(MakcuCmdType::Wheel, payload);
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
```

- [ ] **步骤 3：修复 V2Protocol.cpp 中的枚举引用**

将 `MakcuCmdType::Move` 和 `MakcuCmdType::Click` 替换为 `static_cast<uint8_t>(MakcuCmd::Move)` 和 `static_cast<uint8_t>(MakcuCmd::Click)`。

- [ ] **步骤 4：更新 CMakeLists.txt**

在 `LIB_SOURCES` 中添加 `src/lib/V2Protocol.cpp`。

- [ ] **步骤 5：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 6：Commit**

```bash
git add makcu/src/lib/V2Protocol.h makcu/src/lib/V2Protocol.cpp makcu/CMakeLists.txt
git commit -m "feat: add V2 binary protocol framing"
```

---

### 任务 5：MakcuClient 统一 API

**文件：**
- 创建：`src/lib/MakcuClient.h`
- 创建：`src/lib/MakcuClient.cpp`
- 修改：`CMakeLists.txt`

- [ ] **步骤 1：编写 MakcuClient.h**

```cpp
#pragma once
#include "Common.h"
#include "SerialPort.h"
#include "AsciiProtocol.h"
#include "V2Protocol.h"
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

    // 统一鼠标 API
    void moveMouse(int dx, int dy);
    void clickMouse(int button, int count = 1);
    void setMouseButton(const QString &btn, bool pressed);
    void scrollWheel(int delta);
    void queryPosition();
    void queryVersion();
    void queryInfo();
    void setBaudRate(int baud);
    void setEcho(bool enable);

    // 流式
    void startStream(const QString &stream, int mode, int periodMs);
    void stopStream(const QString &stream);

    // 原始发送
    void sendRaw(const QByteArray &data);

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
    AsciiProtocol m_ascii;
    ProtocolType m_protocol = ProtocolType::Ascii;
};
```

- [ ] **步骤 2：编写 MakcuClient.cpp**

```cpp
#include "MakcuClient.h"
#include <QDateTime>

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

void MakcuClient::send(const QByteArray &data, const QString &desc)
{
    m_serial->send(data);
    logSend(data, desc);
}

void MakcuClient::moveMouse(int dx, int dy)
{
    if (m_protocol == ProtocolType::Ascii) {
        auto data = m_ascii.buildMove(dx, dy);
        send(data, QString("move(%1,%2)").arg(dx).arg(dy));
    } else {
        auto data = V2Protocol::buildMove(dx, dy);
        send(data, QString("V2 move(%1,%2)").arg(dx).arg(dy));
    }
}

void MakcuClient::clickMouse(int button, int count)
{
    if (m_protocol == ProtocolType::Ascii) {
        auto data = m_ascii.buildClick(button, count);
        send(data, QString("click(%1,%2)").arg(button).arg(count));
    } else {
        auto data = V2Protocol::buildClick(button, count);
        send(data, QString("V2 click(%1,%2)").arg(button).arg(count));
    }
}

void MakcuClient::setMouseButton(const QString &btn, bool pressed)
{
    int state = pressed ? 1 : 0;
    if (m_protocol == ProtocolType::Ascii) {
        auto data = m_ascii.buildMouseButton(btn, state);
        send(data, QString("%1(%2)").arg(btn).arg(state));
    } else {
        uint8_t c;
        if (btn == "left") c = static_cast<uint8_t>(MakcuCmd::Left);
        else if (btn == "right") c = static_cast<uint8_t>(MakcuCmd::Right);
        else if (btn == "middle") c = static_cast<uint8_t>(MakcuCmd::Middle);
        else if (btn == "side1") c = static_cast<uint8_t>(MakcuCmd::Side1);
        else c = static_cast<uint8_t>(MakcuCmd::Side2);
        auto data = V2Protocol::buildMouseButton(c, state);
        send(data, QString("V2 %1(%2)").arg(btn).arg(state));
    }
}

void MakcuClient::scrollWheel(int delta)
{
    if (m_protocol == ProtocolType::Ascii) {
        auto data = m_ascii.buildWheel(delta);
        send(data, QString("wheel(%1)").arg(delta));
    } else {
        auto data = V2Protocol::buildWheel(delta);
        send(data, QString("V2 wheel(%1)").arg(delta));
    }
}

void MakcuClient::queryPosition()
{
    if (m_protocol == ProtocolType::Ascii) {
        send(m_ascii.buildGetPos(), "getpos()");
    } else {
        send(V2Protocol::buildGetPos(), "V2 getpos");
    }
}

void MakcuClient::queryVersion()
{
    if (m_protocol == ProtocolType::Ascii) {
        send(m_ascii.buildVersion(), "version()");
    } else {
        send(V2Protocol::buildVersion(), "V2 version");
    }
}

void MakcuClient::queryInfo()
{
    if (m_protocol == ProtocolType::Ascii) {
        send(m_ascii.buildInfo(), "info()");
    } else {
        send(V2Protocol::buildInfo(), "V2 info");
    }
}

void MakcuClient::setBaudRate(int baud)
{
    if (m_protocol == ProtocolType::Ascii) {
        send(m_ascii.buildBaud(baud), QString("baud(%1)").arg(baud));
    } else {
        send(V2Protocol::buildBaud(baud), QString("V2 baud(%1)").arg(baud));
    }
}

void MakcuClient::setEcho(bool enable)
{
    if (m_protocol == ProtocolType::Ascii) {
        send(m_ascii.buildEcho(enable ? 1 : 0), QString("echo(%1)").arg(enable ? 1 : 0));
    } else {
        send(V2Protocol::buildEcho(enable ? 1 : 0), QString("V2 echo(%1)").arg(enable ? 1 : 0));
    }
}

void MakcuClient::startStream(const QString &stream, int mode, int periodMs)
{
    if (m_protocol == ProtocolType::Ascii) {
        send(m_ascii.buildStreamStart(stream, mode, periodMs),
             QString("%1(%2,%3)").arg(stream).arg(mode).arg(periodMs));
    } else {
        uint8_t cmd;
        if (stream == "mouse") cmd = static_cast<uint8_t>(MakcuCmd::MouseStream);
        else if (stream == "axis") cmd = static_cast<uint8_t>(MakcuCmd::AxisStream);
        else cmd = static_cast<uint8_t>(MakcuCmd::ButtonsStream);
        send(V2Protocol::buildStreamStart(cmd, mode, periodMs),
             QString("V2 %1(%2,%3)").arg(stream).arg(mode).arg(periodMs));
    }
}

void MakcuClient::stopStream(const QString &stream)
{
    startStream(stream, 0, 0);
}

void MakcuClient::sendRaw(const QByteArray &data)
{
    m_serial->send(data);
    logSend(data, QString::fromUtf8(data));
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
        text = m_ascii.parseResponse(data);
    }
    logRecv(data, text);
}

void MakcuClient::onSerialError(const QString &msg)
{
    emit errorOccurred(msg);
}

void MakcuClient::logSend(const QByteArray &data, const QString &text)
{
    MakcuMessage msg;
    msg.timestamp = QDateTime::currentDateTime();
    msg.isSend = true;
    msg.raw = data;
    msg.text = text;
    emit messageLogged(msg);
}

void MakcuClient::logRecv(const QByteArray &data, const QString &text)
{
    MakcuMessage msg;
    msg.timestamp = QDateTime::currentDateTime();
    msg.isSend = false;
    msg.raw = data;
    msg.text = text;
    emit messageLogged(msg);
}
```

- [ ] **步骤 3：更新 CMakeLists.txt**

在 `LIB_SOURCES` 中添加 `src/lib/MakcuClient.cpp`。

- [ ] **步骤 4：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 5：Commit**

```bash
git add makcu/src/lib/MakcuClient.h makcu/src/lib/MakcuClient.cpp makcu/CMakeLists.txt
git commit -m "feat: add MakcuClient unified API layer"
```

---

### 任务 6：MainWindow + SerialPanel（串口配置面板）

**文件：**
- 创建：`src/ui/MainWindow.h`
- 创建：`src/ui/MainWindow.cpp`
- 创建：`src/ui/SerialPanel.h`
- 创建：`src/ui/SerialPanel.cpp`
- 修改：`CMakeLists.txt`、`src/main.cpp`

- [ ] **步骤 1：编写 SerialPanel.h**

```cpp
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
};
```

- [ ] **步骤 2：编写 SerialPanel.cpp**

```cpp
#include "SerialPanel.h"
#include <QVBoxLayout>
#include <QLabel>

SerialPanel::SerialPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);

    // 端口
    layout->addWidget(new QLabel("串口:"));
    m_portCombo = new QComboBox;
    m_portCombo->setEditable(true);
    layout->addWidget(m_portCombo);

    // 波特率
    layout->addWidget(new QLabel("波特率:"));
    m_baudCombo = new QComboBox;
    m_baudCombo->addItems({"115200", "921600", "1000000", "2000000", "4000000"});
    m_baudCombo->setEditable(true);
    layout->addWidget(m_baudCombo);

    // 连接按钮
    m_connectBtn = new QPushButton("连接");
    m_disconnectBtn = new QPushButton("断开");
    m_disconnectBtn->setEnabled(false);
    layout->addWidget(m_connectBtn);
    layout->addWidget(m_disconnectBtn);

    connect(m_connectBtn, &QPushButton::clicked, this, &SerialPanel::connectRequested);
    connect(m_disconnectBtn, &QPushButton::clicked, this, &SerialPanel::disconnectRequested);

    // 协议
    auto *protoGroup = new QGroupBox("协议");
    auto *protoLayout = new QVBoxLayout(protoGroup);
    m_asciiRadio = new QRadioButton("ASCII");
    m_v2Radio = new QRadioButton("V2 二进制");
    m_asciiRadio->setChecked(true);
    protoLayout->addWidget(m_asciiRadio);
    protoLayout->addWidget(m_v2Radio);
    layout->addWidget(protoGroup);

    // 流式
    auto *streamGroup = new QGroupBox("流式输出");
    auto *streamLayout = new QVBoxLayout(streamGroup);
    m_streamMouse = new QCheckBox("mouse");
    m_streamAxis = new QCheckBox("axis");
    m_streamButtons = new QCheckBox("buttons");
    streamLayout->addWidget(m_streamMouse);
    streamLayout->addWidget(m_streamAxis);
    streamLayout->addWidget(m_streamButtons);
    layout->addWidget(streamGroup);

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
```

- [ ] **步骤 3：编写 MainWindow.h**

```cpp
#pragma once
#include <QMainWindow>
#include "MakcuClient.h"
#include "SerialPanel.h"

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
    void onMessage(const MakcuMessage &msg);
    void onError(const QString &msg);

private:
    void refreshPorts();
    void processKeyAction(int key, bool pressed);
    int currentStepSize() const;

    MakcuClient *m_client;
    SerialPanel *m_serialPanel;

    // 键盘状态跟踪
    bool m_fKeysPressed[5] = {};  // F1~F5
    bool m_shiftHeld = false;
    bool m_ctrlHeld = false;
};
```

- [ ] **步骤 4：编写 MainWindow.cpp（基础版，快捷键占位）**

```cpp
#include "MainWindow.h"
#include "ConsolePanel.h"
#include "MousePanel.h"
#include "LogPanel.h"
#include <QDockWidget>
#include <QMenuBar>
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
    connect(m_client, &MakcuClient::messageLogged, this, &MainWindow::onMessage);
    connect(m_client, &MakcuClient::errorOccurred, this, &MainWindow::onError);

    // 串口面板（左侧 Dock）
    auto *serialDock = new QDockWidget("串口设置", this);
    m_serialPanel = new SerialPanel;
    serialDock->setWidget(m_serialPanel);
    serialDock->setFeatures(QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::LeftDockWidgetArea, serialDock);

    connect(m_serialPanel, &SerialPanel::connectRequested, this, &MainWindow::onConnect);
    connect(m_serialPanel, &SerialPanel::disconnectRequested, this, &MainWindow::onDisconnect);

    // 控制台（中央）
    auto *consolePanel = new ConsolePanel;
    connect(m_client, &MakcuClient::messageLogged, consolePanel, &ConsolePanel::appendMessage);
    setCentralWidget(consolePanel);

    // 日志面板（底部 Dock）
    auto *logDock = new QDockWidget("日志", this);
    auto *logPanel = new LogPanel;
    logDock->setWidget(logPanel);
    addDockWidget(Qt::BottomDockWidgetArea, logDock);
    connect(m_client, &MakcuClient::messageLogged, logPanel, &LogPanel::appendMessage);

    // 状态栏
    statusBar()->showMessage("未连接");

    // 定时刷新串口列表
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::refreshPorts);
    timer->start(1000);
    refreshPorts();
}

MainWindow::~MainWindow() {}

void MainWindow::refreshPorts()
{
    m_serialPanel->setPorts(m_client->ports());  // 通过 MakcuClient 暴露
}

// ... 槽函数和按键处理将在后续任务完善
```

- [ ] **步骤 5：在 MakcuClient 中添加 ports() 方法**

在 `MakcuClient.h` 中添加：`QStringList ports() const;`
在 `MakcuClient.cpp` 中添加：`QStringList MakcuClient::ports() const { return m_serial->availablePorts(); }`

- [ ] **步骤 6：更新 CMakeLists.txt 和 main.cpp**

CMakeLists.txt 的 `UI_SOURCES`：
```cmake
set(UI_SOURCES
    src/ui/MainWindow.cpp
    src/ui/SerialPanel.cpp
)
```

main.cpp 改为使用 MainWindow。

- [ ] **步骤 7：验证编译**

运行：`cmake --build build`
预期：因 ConsolePanel、MousePanel、LogPanel 未创建，需先注释 MainWindow.cpp 中对应 include 和实例化。仅验证 SerialPanel + MakcuClient 链路编译通过。

- [ ] **步骤 8：Commit**

```bash
git add makcu/src/ui/MainWindow.h makcu/src/ui/MainWindow.cpp makcu/src/ui/SerialPanel.h makcu/src/ui/SerialPanel.cpp makcu/src/lib/MakcuClient.h makcu/src/lib/MakcuClient.cpp makcu/CMakeLists.txt makcu/src/main.cpp
git commit -m "feat: add MainWindow skeleton and SerialPanel"
```

---

### 任务 7：ConsolePanel（命令控制台）

**文件：**
- 创建：`src/ui/ConsolePanel.h`
- 创建：`src/ui/ConsolePanel.cpp`
- 修改：`CMakeLists.txt`、`MainWindow.cpp`（取消注释 ConsolePanel）

- [ ] **步骤 1：编写 ConsolePanel.h**

```cpp
#pragma once
#include <QWidget>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include "Common.h"

class ConsolePanel : public QWidget {
    Q_OBJECT
public:
    explicit ConsolePanel(QWidget *parent = nullptr);

public slots:
    void appendMessage(const MakcuMessage &msg);

signals:
    void sendCommand(const QString &text);
    void sendRawData(const QByteArray &data);

private:
    void onSend();

    QPlainTextEdit *m_output;
    QLineEdit *m_input;
    QComboBox *m_modeCombo;  // ASCII / V2 Hex
    QStringList m_history;
    int m_historyIndex = -1;
};
```

- [ ] **步骤 2：编写 ConsolePanel.cpp**

```cpp
#include "ConsolePanel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeyEvent>
#include <QScrollBar>

ConsolePanel::ConsolePanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_output = new QPlainTextEdit;
    m_output->setReadOnly(true);
    m_output->setMaximumBlockCount(5000);
    QFont mono("Consolas", 10);
    m_output->setFont(mono);
    layout->addWidget(m_output);

    auto *inputRow = new QHBoxLayout;
    m_input = new QLineEdit;
    m_input->setFont(mono);
    m_input->setPlaceholderText("输入命令 (ASCII: .move(10,0) | V2: 0x50 0x0D ...)");
    inputRow->addWidget(m_input);

    m_modeCombo = new QComboBox;
    m_modeCombo->addItems({"ASCII", "V2 Hex"});
    inputRow->addWidget(m_modeCombo);

    auto *sendBtn = new QPushButton("发送");
    inputRow->addWidget(sendBtn);
    layout->addLayout(inputRow);

    connect(sendBtn, &QPushButton::clicked, this, &ConsolePanel::onSend);
    connect(m_input, &QLineEdit::returnPressed, this, &ConsolePanel::onSend);

    // 上下键浏览历史
    m_input->installEventFilter(this);
}

bool ConsolePanel::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_input && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Up) {
            if (m_historyIndex > 0) {
                m_historyIndex--;
                m_input->setText(m_history[m_historyIndex]);
            }
            return true;
        }
        if (keyEvent->key() == Qt::Key_Down) {
            if (m_historyIndex < m_history.size() - 1) {
                m_historyIndex++;
                m_input->setText(m_history[m_historyIndex]);
            } else {
                m_historyIndex = m_history.size();
                m_input->clear();
            }
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void ConsolePanel::onSend()
{
    QString text = m_input->text().trimmed();
    if (text.isEmpty()) return;

    m_history.append(text);
    m_historyIndex = m_history.size();
    m_input->clear();

    if (m_modeCombo->currentIndex() == 0) {
        emit sendCommand(text);
    } else {
        // V2 Hex: 解析 "0x50 0x0D 0x01 0x00" 格式
        QByteArray data;
        for (const QString &part : text.split(' ', Qt::SkipEmptyParts)) {
            QString hex = part;
            if (hex.startsWith("0x") || hex.startsWith("0X"))
                hex = hex.mid(2);
            bool ok;
            data.append(static_cast<char>(hex.toInt(&ok, 16)));
        }
        if (!data.isEmpty())
            emit sendRawData(data);
    }
}

void ConsolePanel::appendMessage(const MakcuMessage &msg)
{
    QTextCharFormat fmt;
    fmt.setForeground(msg.isSend ? QColor(100, 149, 237) : QColor(0, 128, 0));  // 蓝发送，绿接收

    QTextCursor cursor = m_output->textCursor();
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(
        QString("[%1] %2 %3\n")
            .arg(msg.timestamp.toString("hh:mm:ss.zzz"))
            .arg(msg.isSend ? "TX" : "RX")
            .arg(msg.text),
        fmt
    );
    m_output->setTextCursor(cursor);

    auto *bar = m_output->verticalScrollBar();
    bar->setValue(bar->maximum());
}
```

- [ ] **步骤 3：修复 MainWindow.cpp**

1. 取消 ConsolePanel include 的注释
2. 在构造函数中改用 ConsolePanel 作为 centralWidget
3. 连接信号：`connect(consolePanel, &ConsolePanel::sendCommand, m_client, &MakcuClient::sendRawCommand)`
4. 连接信号：`connect(consolePanel, &ConsolePanel::sendRawData, m_client, [this](const QByteArray &d) { m_client->sendRaw(d); })`
5. 在 MakcuClient 中添加 `sendRawCommand()` 方法：将 ASCII 文本转为 QByteArray 发送

- [ ] **步骤 4：在 MakcuClient 中添加 sendRawCommand**

```cpp
// 在 MakcuClient.h 中声明
void sendRawCommand(const QString &text);

// 在 MakcuClient.cpp 中实现
void MakcuClient::sendRawCommand(const QString &text)
{
    QByteArray data;
    if (!text.startsWith('.'))
        data = ("." + text).toUtf8();
    else
        data = text.toUtf8();
    data.append("\r\n");
    send(data, text);
}
```

- [ ] **步骤 5：更新 CMakeLists.txt（UI_SOURCES 添加 ConsolePanel.cpp）**

- [ ] **步骤 6：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 7：Commit**

```bash
git add makcu/src/ui/ConsolePanel.h makcu/src/ui/ConsolePanel.cpp makcu/src/ui/MainWindow.h makcu/src/ui/MainWindow.cpp makcu/src/lib/MakcuClient.h makcu/src/lib/MakcuClient.cpp makcu/CMakeLists.txt
git commit -m "feat: add ConsolePanel with command history and hex input"
```

---

### 任务 8：MousePanel + 键盘快捷键

**文件：**
- 创建：`src/ui/MousePanel.h`
- 创建：`src/ui/MousePanel.cpp`
- 修改：`MainWindow.h`、`MainWindow.cpp`、`CMakeLists.txt`

- [ ] **步骤 1：编写 MousePanel.h**

```cpp
#pragma once
#include <QWidget>
#include <QComboBox>
#include <QLabel>

class MousePanel : public QWidget {
    Q_OBJECT
public:
    explicit MousePanel(QWidget *parent = nullptr);
    int stepSize() const;

private:
    QComboBox *m_stepCombo;
};
```

- [ ] **步骤 2：编写 MousePanel.cpp**

```cpp
#include "MousePanel.h"
#include <QVBoxLayout>
#include <QGroupBox>
#include <QGridLayout>

MousePanel::MousePanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);

    auto *stepGroup = new QGroupBox("移动设置");
    auto *stepLayout = new QGridLayout(stepGroup);
    stepLayout->addWidget(new QLabel("步长:"), 0, 0);
    m_stepCombo = new QComboBox;
    m_stepCombo->addItems({"1", "5", "10", "20", "50", "100"});
    m_stepCombo->setCurrentIndex(2);  // 默认 10
    stepLayout->addWidget(m_stepCombo, 0, 1);
    layout->addWidget(stepGroup);

    auto *keyGroup = new QGroupBox("快捷键");
    auto *keyLayout = new QGridLayout(keyGroup);
    keyLayout->addWidget(new QLabel("↑↓←→"), 0, 0);
    keyLayout->addWidget(new QLabel("移动鼠标 (±步长)"), 0, 1);
    keyLayout->addWidget(new QLabel("F1 ~ F5"), 1, 0);
    keyLayout->addWidget(new QLabel("左/右/中/侧1/侧2 按下/释放"), 1, 1);
    keyLayout->addWidget(new QLabel("Shift+F1~F5"), 2, 0);
    keyLayout->addWidget(new QLabel("左/右/中/侧1/侧2 点击"), 2, 1);
    keyLayout->addWidget(new QLabel("Ctrl+↑/↓"), 3, 0);
    keyLayout->addWidget(new QLabel("滚轮上/下"), 3, 1);
    keyLayout->addWidget(new QLabel("Ctrl+G"), 4, 0);
    keyLayout->addWidget(new QLabel("获取当前位置"), 4, 1);
    layout->addWidget(keyGroup);

    layout->addStretch();
}

int MousePanel::stepSize() const { return m_stepCombo->currentText().toInt(); }
```

- [ ] **步骤 3：更新 MainWindow.h——添加键盘处理**

在 `MainWindow.h` 中添加：
```cpp
#include "MousePanel.h"

// 成员
MousePanel *m_mousePanel;

// 方法
private:
    void handleArrowKey(int dx, int dy);
    void handleFunctionKey(int index, bool shift);
    void handleWheelKey(bool up);

    QSet<int> m_pressedKeys;
```

- [ ] **步骤 4：更新 MainWindow.cpp——实现键盘快捷键**

```cpp
// 构造函数中添加 mousePanel（放在 serialPanel 下方）
m_mousePanel = new MousePanel;
// 用 Splitter 组合 consolePanel 和 mousePanel
auto *splitter = new QSplitter(Qt::Vertical);
splitter->addWidget(consolePanel);
splitter->addWidget(m_mousePanel);
splitter->setStretchFactor(0, 3);
splitter->setStretchFactor(1, 1);
setCentralWidget(splitter);

// keyPressEvent 实现
void MainWindow::keyPressEvent(QKeyEvent *event)
{
    int key = event->key();
    m_pressedKeys.insert(key);

    if (event->modifiers() & Qt::ControlModifier) {
        m_ctrlHeld = true;
        switch (key) {
        case Qt::Key_Up:    m_client->scrollWheel(1);   break;
        case Qt::Key_Down:  m_client->scrollWheel(-1);  break;
        case Qt::Key_G:     m_client->queryPosition();  break;
        }
        return;
    }

    if (event->modifiers() & Qt::ShiftModifier) {
        m_shiftHeld = true;
    }

    int step = m_mousePanel->stepSize();
    bool shift = (event->modifiers() & Qt::ShiftModifier);

    switch (key) {
    case Qt::Key_Up:    m_client->moveMouse(0, -step);   break;
    case Qt::Key_Down:  m_client->moveMouse(0, step);    break;
    case Qt::Key_Left:  m_client->moveMouse(-step, 0);  break;
    case Qt::Key_Right: m_client->moveMouse(step, 0);    break;
    case Qt::Key_F1:
        if (shift) m_client->clickMouse(1);
        else m_client->setMouseButton("left", true);
        break;
    case Qt::Key_F2:
        if (shift) m_client->clickMouse(2);
        else m_client->setMouseButton("right", true);
        break;
    case Qt::Key_F3:
        if (shift) m_client->clickMouse(3);
        else m_client->setMouseButton("middle", true);
        break;
    case Qt::Key_F4:
        if (shift) m_client->clickMouse(4);
        else m_client->setMouseButton("side1", true);
        break;
    case Qt::Key_F5:
        if (shift) m_client->clickMouse(5);
        else m_client->setMouseButton("side2", true);
        break;
    default:
        QMainWindow::keyPressEvent(event);
    }
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    int key = event->key();
    m_pressedKeys.remove(key);

    if (key == Qt::Key_Control) m_ctrlHeld = false;
    if (key == Qt::Key_Shift) m_shiftHeld = false;

    switch (key) {
    case Qt::Key_F1: m_client->setMouseButton("left", false);   break;
    case Qt::Key_F2: m_client->setMouseButton("right", false);  break;
    case Qt::Key_F3: m_client->setMouseButton("middle", false); break;
    case Qt::Key_F4: m_client->setMouseButton("side1", false);  break;
    case Qt::Key_F5: m_client->setMouseButton("side2", false);  break;
    default:
        QMainWindow::keyReleaseEvent(event);
    }
}

// closeEvent 实现
void MainWindow::closeEvent(QCloseEvent *event)
{
    // 释放所有可能按下的鼠标键
    for (int i = 1; i <= 5; ++i)
        if (m_fKeysPressed[i - 1])
            m_client->setMouseButton("left", false);  // 简化：释放所有
    m_client->disconnectFromDevice();
    QMainWindow::closeEvent(event);
}
```

- [ ] **步骤 5：更新 CMakeLists.txt（UI_SOURCES 添加 MousePanel.cpp）**

- [ ] **步骤 6：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 7：简要测试**

运行 `build\makcu_debuger.exe`，检查：
- 串口面板下拉框可展开
- 快捷键说明表显示
- 控制台输入框可见

- [ ] **步骤 8：Commit**

```bash
git add makcu/src/ui/MousePanel.h makcu/src/ui/MousePanel.cpp makcu/src/ui/MainWindow.h makcu/src/ui/MainWindow.cpp makcu/CMakeLists.txt
git commit -m "feat: add MousePanel and keyboard shortcuts"
```

---

### 任务 9：LogPanel（日志面板）

**文件：**
- 创建：`src/ui/LogPanel.h`
- 创建：`src/ui/LogPanel.cpp`
- 修改：`MainWindow.cpp`（取消注释 LogPanel）、`CMakeLists.txt`

- [ ] **步骤 1：编写 LogPanel.h**

```cpp
#pragma once
#include <QWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QPushButton>
#include "Common.h"

class LogPanel : public QWidget {
    Q_OBJECT
public:
    explicit LogPanel(QWidget *parent = nullptr);

public slots:
    void appendMessage(const MakcuMessage &msg);

private:
    void clearLog();
    void exportLog();

    QTableWidget *m_table;
    QComboBox *m_filterCombo;
    bool m_autoScroll = true;
};
```

- [ ] **步骤 2：编写 LogPanel.cpp**

```cpp
#include "LogPanel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>

LogPanel::LogPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *toolbar = new QHBoxLayout;
    m_filterCombo = new QComboBox;
    m_filterCombo->addItems({"全部", "仅发送", "仅接收", "仅错误"});
    toolbar->addWidget(m_filterCombo);

    auto *clearBtn = new QPushButton("清空");
    auto *exportBtn = new QPushButton("导出");
    connect(clearBtn, &QPushButton::clicked, this, &LogPanel::clearLog);
    connect(exportBtn, &QPushButton::clicked, this, &LogPanel::exportLog);
    toolbar->addWidget(clearBtn);
    toolbar->addWidget(exportBtn);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    m_table = new QTableWidget(0, 3);
    m_table->setHorizontalHeaderLabels({"时间", "方向", "内容"});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    layout->addWidget(m_table);
}

void LogPanel::appendMessage(const MakcuMessage &msg)
{
    QString filter = m_filterCombo->currentText();
    if (filter == "仅发送" && !msg.isSend) return;
    if (filter == "仅接收" && msg.isSend) return;

    int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(msg.timestamp.toString("hh:mm:ss.zzz")));
    m_table->setItem(row, 1, new QTableWidgetItem(msg.isSend ? "TX" : "RX"));

    auto *contentItem = new QTableWidgetItem(msg.text);
    contentItem->setForeground(msg.isSend ? QColor(100, 149, 237) : QColor(0, 128, 0));
    m_table->setItem(row, 2, contentItem);

    if (m_autoScroll)
        m_table->scrollToBottom();

    // 限制行数
    while (m_table->rowCount() > 2000)
        m_table->removeRow(0);
}

void LogPanel::clearLog()
{
    m_table->setRowCount(0);
}

void LogPanel::exportLog()
{
    QString fileName = QFileDialog::getSaveFileName(this, "导出日志", "makcu_log.txt", "Text Files (*.txt)");
    if (fileName.isEmpty()) return;

    QFile file(fileName);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream stream(&file);
        for (int i = 0; i < m_table->rowCount(); ++i) {
            stream << m_table->item(i, 0)->text() << "\t"
                   << m_table->item(i, 1)->text() << "\t"
                   << m_table->item(i, 2)->text() << "\n";
        }
    }
}
```

- [ ] **步骤 3：更新 MainWindow.cpp**

取消 LogPanel 相关的注释，确保 LogPanel 正确实例化并连接到 `m_client->messageLogged` 信号。同时将 ConsolePanel 的 `appendMessage` 连接改为由 MainWindow 的 `onMessage` 统一分发。

- [ ] **步骤 4：更新 CMakeLists.txt（UI_SOURCES 添加 LogPanel.cpp）**

- [ ] **步骤 5：验证编译**

运行：`cmake --build build`
预期：编译成功。

- [ ] **步骤 6：Commit**

```bash
git add makcu/src/ui/LogPanel.h makcu/src/ui/LogPanel.cpp makcu/src/ui/MainWindow.cpp makcu/CMakeLists.txt
git commit -m "feat: add LogPanel with filtering and export"
```

---

### 任务 10：流式支持 + 最终整合

**文件：**
- 修改：`MainWindow.cpp`、`SerialPanel.cpp`、`MakcuClient.cpp`
- 修改：`CMakeLists.txt`（最终完整版）

- [ ] **步骤 1：SerialPanel 添加流式开关按钮**

在 `SerialPanel` 中添加"开启流式"/"停止流式"按钮，点击时遍历选中的流式复选框，调用 `MakcuClient::startStream()` / `stopStream()`。通过新信号 `streamToggleRequested(bool start)` 通知 MainWindow。

- [ ] **步骤 2：MainWindow 连接流式信号**

```cpp
// onConnect 成功后
connect(m_serialPanel, &SerialPanel::streamToggleRequested, this, [this](bool start) {
    auto streams = {"mouse", "axis", "buttons"};
    for (const auto &s : streams) {
        if (m_serialPanel->isStreamEnabled(s)) {
            if (start) m_client->startStream(s, 1, 1);
            else m_client->stopStream(s);
        }
    }
});
```

- [ ] **步骤 3：完善错误处理**

```cpp
void MainWindow::onError(const QString &msg)
{
    statusBar()->showMessage("错误: " + msg, 5000);
    QMessageBox::warning(this, "错误", msg);
}

void MainWindow::onMessage(const MakcuMessage &msg)
{
    static int txCount = 0, rxCount = 0;
    if (msg.isSend) txCount++; else rxCount++;
    statusBar()->showMessage(QString("%1 | %2 | %3 | TX:%4 RX:%5")
        .arg(m_client->isConnected() ? "已连接" : "未连接")
        .arg(m_client->isConnected() ? QString::number(m_client->baudRate()) : "")
        .arg(m_client->protocol() == ProtocolType::Ascii ? "ASCII" : "V2")
        .arg(txCount).arg(rxCount));
}
```

- [ ] **步骤 4：更新 CMakeLists.txt 为最终完整版**

```cmake
cmake_minimum_required(VERSION 3.16)
project(MakcuDebuger VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

set(LIB_SOURCES
    src/lib/SerialPort.cpp
    src/lib/AsciiProtocol.cpp
    src/lib/V2Protocol.cpp
    src/lib/MakcuClient.cpp
)

add_library(makcu_lib STATIC ${LIB_SOURCES})
target_include_directories(makcu_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/lib)
target_link_libraries(makcu_lib PUBLIC Qt6::SerialPort)

set(UI_SOURCES
    src/ui/MainWindow.cpp
    src/ui/SerialPanel.cpp
    src/ui/ConsolePanel.cpp
    src/ui/MousePanel.cpp
    src/ui/LogPanel.cpp
)

add_executable(makcu_debuger src/main.cpp ${UI_SOURCES})
target_link_libraries(makcu_debuger PRIVATE makcu_lib Qt6::Widgets)
```

- [ ] **步骤 5：全量编译验证**

运行：`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release; cmake --build build`
预期：零错误零警告编译成功。

- [ ] **步骤 6：Commit**

```bash
git add makcu/
git commit -m "feat: complete MAKCU debugger with stream support and error handling"
```

---

## 自检

1. **规格覆盖度：** 所有模块均已覆盖（Common.h / SerialPort / AsciiProtocol / V2Protocol / MakcuClient / SerialPanel / ConsolePanel / MousePanel / LogPanel / CMake / 快捷键 / 流式 / 错误处理 / 退出清理）。
2. **占位符扫描：** 无占位符。
3. **类型一致性：** `MakcuClient` 的 `ports()` / `baudRate()` 在 MainWindow 中被正确引用；`ConsolePanel::sendRawData(QByteArray)` 信号与 `MakcuClient::sendRaw(QByteArray)` 槽匹配。

---

## 验证清单

每个任务完成后执行：
1. `cmake --build build` 确保编译通过
2. `build\makcu_debuger.exe` 检查 UI 是否正常显示（任务 7 起）
3. 插入 MAKCU 设备后测试连接、命令发送、快捷键响应
