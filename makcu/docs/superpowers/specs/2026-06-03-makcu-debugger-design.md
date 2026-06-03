# MAKCU 串口调试工具 设计规格

> **目标：** C++/Qt 桌面工具，通过串口调试 MAKCU 设备，验证鼠标控制功能。核心通信库后续整合到 cVersion。

**技术栈：** C++17, Qt6 (Widgets + SerialPort), CMake + Ninja

---

## 架构

```
makcu/
├── src/lib/          可复用通信库（仅依赖 QtSerialPort，无 Widgets）
├── src/ui/           Qt 界面层（依赖 lib）
├── src/main.cpp      入口
└── CMakeLists.txt
```

**层级关系：** UI 层 → MakcuClient → Protocol(ASCII/V2) → SerialPort → MAKCU 设备

**数据流：**
```
用户操作 → UI Panel → MakcuClient → Protocol → SerialPort → MAKCU
MAKCU → SerialPort → Protocol → MakcuClient → 信号 → UI Panel 更新
```

---

## 核心库 (lib/)

### Common.h
共享类型定义：`MakcuCmd` 枚举（覆盖全部 V2 命令字）、`ProtocolType`（Ascii/V2）枚举、`MakcuMessage` 收发记录结构体。

### SerialPort
封装 `QSerialPort`：端口枚举、打开/关闭、读写、信号通知（dataReceived/connected/disconnected/errorOccurred）。`changeBaudRate()` 后由上层负责重连。

### AsciiProtocol
构建 ASCII 命令（`.move(10,0)` 格式），解析返回（去除 `km.` 前缀和 `>>>` 提示符）。覆盖所有鼠标控制命令（move/click/left/right/middle/side1/side2/wheel/getpos/mo）及系统命令（baud/version/info/echo）。

### V2Protocol
构建二进制帧 `[0x50][CMD][LEN_LO][LEN_HI][PAYLOAD]`，多字节小端序。解析返回帧（cmd + status + payload）。覆盖与 AsciiProtocol 相同的命令集。

### MakcuClient
统一 API 层，持有 SerialPort + AsciiProtocol + V2Protocol。根据当前 `ProtocolType` 自动路由。扁平化接口：`moveMouse(dx, dy)`、`clickMouse(button, count)`、`setMouseButton(btn, pressed)`、`scrollWheel(delta)`、`sendRaw(data)`、`queryVersion()`、`queryInfo()`、`startStream(stream, mode, periodMs)`、`stopStream(stream)`。通过信号通知 UI：`messageLogged`、`streamDataReceived`、`errorOccurred`、`connected`、`disconnected`。

---

## UI 界面 (ui/)

### 布局概览
左侧 QDockWidget（串口配置 + 流式开关），中间控制台 + 鼠标面板，底部日志面板，状态栏显示连接状态。

### SerialPanel
端口下拉选择、波特率选择（115200/921600/1000000/2000000/4000000）、连接/断开按钮、协议切换（ASCII/V2）、流式复选框（mouse/axis/buttons）及开启按钮。

### ConsolePanel
命令输入栏（带历史记录，↑↓ 浏览），发送区支持 ASCII 文本或 V2 十六进制输入（空格分隔），输出区用颜色区分发送（蓝色）和接收（绿色）。

### MousePanel
步长下拉选择（1/5/10/20/50/100），快捷键说明表。所有操作通过全局键盘快捷键触发：
- ↑↓←→：移动鼠标（±步长）
- F1~F5：鼠标键 按下/释放（左/右/中/侧1/侧2）
- Shift+F1~F5：鼠标键 点击
- Ctrl+↑：滚轮上，Ctrl+↓：滚轮下
- Ctrl+G：获取当前位置
快捷键在 `MainWindow` 层通过 `QShortcut` 或 `keyPressEvent` 实现，调用 `MakcuClient` 对应方法。

### LogPanel
表格视图，列：时间戳 | 方向(TX/RX) | 内容。支持过滤（全部/发送/接收/错误）、清空、自动滚动、导出。

---

## 构建配置

- CMake 3.16+，C++17，AUTOMOC ON
- `find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)`
- `makcu_lib`：静态库，链接 `Qt6::SerialPort`
- `makcu_debuger`：可执行文件，链接 `makcu_lib` + `Qt6::Widgets`

---

## 非功能需求

- 异常处理：串口打开失败/断连弹窗提示，不崩溃
- 波特率切换：发送 `.baud()` 后提示用户需要在设备上确认，重连逻辑由用户手动触发
- 线程安全：QSerialPort 的读写在同一线程，流式数据通过 Qt 事件循环处理
- 退出清理：关闭流式、释放按键、断开串口
