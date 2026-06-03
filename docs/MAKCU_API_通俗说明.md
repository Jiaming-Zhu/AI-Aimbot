# MAKCU API 通俗说明

来源：[MAKCU API 官方文档](https://www.makcu.com/cn/api#bypass)  
协议：KM 主机协议 v3.9  
整理日期：2026-06-02

## 1. 这份 API 是什么

MAKCU API 是一套通过串口和 MAKCU 设备通信的键鼠控制协议。电脑作为主机，通过串口发送命令；MAKCU 设备收到命令后，控制或读取连接在它上面的鼠标、键盘。

它主要能做这些事：

- 注入鼠标动作：移动、点击、滚轮、按键按下/释放。
- 注入键盘动作：按下、释放、点击、输入字符串、按键屏蔽、重映射。
- 读取设备状态：鼠标按键、轴移动、键盘状态、固件版本、设备信息。
- 开启流式输出：持续把鼠标/键盘的原始数据或修改后数据发回主机。
- 管理设备：波特率、回显、LED、日志、序列号、重启等。
- 使用 `bypass`：阻止某类 HID 端点继续写到 USB，同时把原始输入数据流式输出到串口。

简单说：这是一个“通过串口操作键鼠设备”的协议。

## 2. 两套协议：ASCII 和 V2 二进制

官方文档同时提供两套 API。

| 协议 | 适合场景 | 优点 | 缺点 |
|---|---|---|---|
| 传统 API（ASCII） | 调试、脚本、手工测试 | 命令可读，容易用串口工具直接发 | 文本解析开销更高，不适合极高频率 |
| V2 API（二进制） | 程序集成、高频控制、流式数据 | 帧结构固定，效率高，返回值更明确 | 需要自己打包/解析字节 |

如果只是先跑通设备，建议先用 ASCII。  
如果要写正式程序，尤其要高频读写鼠标数据，建议用 V2 二进制。

## 3. 基本通信规则

### 3.1 方向

- RX：主机发送给设备。
- TX：设备返回给主机。

也可以理解为：

- 你发命令给 MAKCU。
- MAKCU 返回结果、确认或流式数据。

### 3.2 GET 和 SET

文档里很多命令写成 `GET/SET`。

- `GET`：不带参数，查询当前状态。
- `SET`：带参数，设置状态或执行动作。

例如 ASCII：

```text
.baud()
```

表示查询当前波特率。

```text
.baud(921600)
```

表示设置波特率为 `921600`。

## 4. 传统 ASCII API

### 4.1 发送格式

ASCII 命令从 `.` 开始，以 `)` 结束。

示例：

```text
.move(10,-3)
.left(1)
.left(0)
.version()
```

注意：发送命令时不需要加 `km.` 前缀。

### 4.2 返回格式

设备返回时会带 `km.` 前缀，并以换行和提示符结尾。

常见返回大概长这样：

```text
km.version(...)
>>>
```

很多 SET 命令会把你发的内容回显回来，表示 ACK。这个行为可以用 `echo(0)` 关闭。

### 4.3 ASCII 的可选二进制包裹

传统 API 还支持一种包裹帧：

```text
DE AD <lenLE:2> <ASCII 或二进制负载>
```

其中 `lenLE` 是小端序的长度。一般调试时可以先不用这个，直接发 `.command(...)` 更直观。

## 5. V2 二进制 API

### 5.1 帧格式

V2 所有命令都用统一帧结构：

```text
[0x50] [CMD] [LEN_LO] [LEN_HI] [PAYLOAD...]
```

字段含义：

| 字段 | 含义 |
|---|---|
| `0x50` | 固定帧头 |
| `CMD` | 命令字节 |
| `LEN_LO/LEN_HI` | payload 长度，小端序 |
| `PAYLOAD` | 命令参数 |

### 5.2 返回格式

SET 命令通常返回：

```text
[0x50] [CMD] [LEN_LO] [LEN_HI] [status]
```

`status`：

- `0x00`：成功。
- `0x01`：失败。

GET 命令会返回对应 payload。多字节数字使用小端序，比如 `u16/u32/i16` 都要按小端解析。

## 6. 鼠标 API

### 6.1 单个鼠标键

ASCII 命令：

```text
.left([state])
.right([state])
.middle([state])
.side1([state])
.side2([state])
```

`state`：

| 值 | 含义 |
|---|---|
| `0` | 释放，并发送鼠标帧 |
| `1` | 按下 |
| `2` | 静默释放，只改内部状态，不发送帧 |

无参数时是查询。

V2 对应命令字：

| 鼠标键 | CMD |
|---|---|
| left | `0x08` |
| right | `0x11` |
| middle | `0x0A` |
| side1 | `0x12` |
| side2 | `0x13` |

查询返回的状态含义：

| 值 | 含义 |
|---|---|
| `0` | 没有按下 |
| `1` | 原始输入按下 |
| `2` | 注入输入按下 |
| `3` | 原始和注入都按下 |

### 6.2 点击

ASCII：

```text
.click(button[,count[,delay_ms]])
```

V2：

```text
CMD 0x04
payload: [button:u8] [count:u8] [delay_ms:u8]
```

参数：

- `button`：1 到 5，分别是左、右、中、侧键1、侧键2。
- `count`：点击次数。
- `delay_ms`：点击间隔；`0` 或省略时使用随机 35-75ms。

### 6.3 连发 turbo

ASCII：

```text
.turbo([button[,delay_ms]])
```

用途：按住某个鼠标键时，自动循环按下/释放。

常用方式：

```text
.turbo(1,500)  // 左键每 500ms 切换一次按下/释放
.turbo(1,0)    // 关闭左键连发
.turbo(0)      // 关闭所有连发
.turbo()       // 查询当前连发设置
```

V2 对应 `CMD 0x17`，查询时会返回 5 个鼠标键各自的延迟值。

### 6.4 相对移动 move

ASCII：

```text
.move(dx,dy[,segments[,cx1,cy1[,cx2,cy2]]])
```

V2：

```text
CMD 0x0D
payload: [dx:i16] [dy:i16] [segments:u8] [cx1:i8] [cy1:i8]
```

含义：

- `dx/dy`：相对移动距离。
- `segments`：分段数，默认 1，最大 512。
- `cx1/cy1/cx2/cy2`：可选三次贝塞尔控制点，让移动轨迹更平滑。

最简单示例：

```text
.move(10,-3)
```

表示鼠标向右移动 10，向上移动 3。

### 6.5 绝对移动 moveto

ASCII：

```text
.moveto(x,y[,segments[,cx1,cy1[,cx2,cy2]]])
```

V2 对应 `CMD 0x0E`。

用途：移动到虚拟屏幕坐标 `(x, y)`。  
实际内部仍会换算成相对移动量。

使用前通常要确认虚拟屏幕尺寸：

```text
.screen()
.screen(1920,1080)
```

### 6.6 滚轮和横向滚动

ASCII：

```text
.wheel(delta)
.pan([steps])
.tilt([steps])
```

V2：

| 功能 | CMD |
|---|---|
| wheel | `0x18` |
| pan | `0x0F` |
| tilt | `0x16` |

注意：`wheel(delta)` 在 Windows 下单次命令会被限制为 `-1`、`0` 或 `1`。

### 6.7 获取当前位置

ASCII：

```text
.getpos()
```

V2：

```text
CMD 0x05
GET response: [x:i16] [y:i16]
```

返回当前指针位置。

### 6.8 静默点击 silent

ASCII：

```text
.silent(x,y)
```

V2 对应 `CMD 0x14`。

作用：移动到指定坐标并执行一次静默左键点击。

### 6.9 原始鼠标帧 mo

ASCII：

```text
.mo(buttons,x,y,wheel,pan,tilt)
```

V2 对应 `CMD 0x0B`。

它会一次性发送完整鼠标帧：

- `buttons`：鼠标按键位掩码。
- `x/y`：移动增量。
- `wheel/pan/tilt`：滚轮、水平滚动、倾斜滚动。

特殊用法：

```text
.mo(0)
```

用于清除所有状态。

## 7. 鼠标高级功能

### 7.1 lock：锁定物理输入

ASCII 格式：

```text
.lock_<target>([state])
```

`target` 是命令名的一部分，不是参数。

常见目标：

| 目标 | 含义 |
|---|---|
| `ml` | 左键 |
| `mm` | 中键 |
| `mr` | 右键 |
| `ms1` | 侧键1 |
| `ms2` | 侧键2 |
| `mx` | X 轴 |
| `my` | Y 轴 |
| `mw` | 滚轮 |
| `mx+` / `mx-` | 只锁 X 正向/负向 |
| `my+` / `my-` | 只锁 Y 正向/负向 |
| `mw+` / `mw-` | 只锁滚轮正向/负向 |

示例：

```text
.lock_mx(1)   // 锁定所有 X 轴移动
.lock_mx+(1)  // 只锁定向右移动
.lock_ml(1)   // 锁定左键
.lock_ml(0)   // 解锁左键
```

V2 对应 `CMD 0x09`。

### 7.2 catch：捕获被锁定的按钮

ASCII 格式：

```text
.catch_<target>([mode])
```

只适用于按钮，不适用于轴。使用前要先 `lock` 对应按钮。

`mode`：

| 值 | 含义 |
|---|---|
| `0` | 自动 |
| `1` | 手动 |

示例：

```text
.lock_ml(1)
.catch_ml(1)
```

V2 对应 `CMD 0x03`。注意：V2 文档里的 `catch` 是全局捕获模式，模式值为 `0=关闭`、`1=注入`、`2=锁定`，和 ASCII 的 `catch_<target>` 写法不完全一样。

### 7.3 鼠标重映射

这些命令只影响物理输入，不影响 API 注入的输入。

按钮重映射：

```text
.remap_button([src,dst])
```

常见用法：

```text
.remap_button()     // 查询
.remap_button(1,2)  // 左键映射为右键
.remap_button(1,0)  // 清除左键映射
.remap_button(0)    // 重置所有按钮映射
```

轴重映射：

```text
.remap_axis([inv_x,inv_y,swap])
.invert_x([state])
.invert_y([state])
.swap_xy([state])
```

V2 对应：

| 功能 | CMD |
|---|---|
| remap_button | `0x10` |
| remap_axis | `0x19` |
| invert_x | `0x06` |
| invert_y | `0x07` |
| swap_xy | `0x15` |

## 8. 键盘 API

键盘命令支持 HID 数字码，也支持字符串名称。ASCII 里可以写 `'a'`、`"enter"`、`"shift"` 这类名字；V2 里主要传 HID 码。

### 8.1 按下和释放

ASCII：

```text
.down(key)
.up(key)
```

V2：

| 功能 | CMD |
|---|---|
| down | `0xA2` |
| up | `0xAA` |

示例：

```text
.down("shift")
.down("a")
.up("a")
.up("shift")
```

### 8.2 按一下 press

ASCII：

```text
.press(key[,delay_ms])
```

V2 对应 `CMD 0xA7`。

作用：自动完成按下、等待、释放。  
`delay_ms` 省略时使用随机 35-75ms。

示例：

```text
.press("enter")
.press("a",50)
```

### 8.3 查询按键状态

ASCII：

```text
.isdown(key)
```

V2 对应 `CMD 0xA4`。

返回某个键当前是否处于按下状态。

### 8.4 输入字符串

ASCII：

```text
.string(text)
```

V2 对应 `CMD 0xA9`，payload 是 ASCII 字节数组，最大 256 字节。

示例：

```text
.string("hello")
```

### 8.5 键盘屏蔽 mask

ASCII：

```text
.mask([key[,state]])
```

V2 对应 `CMD 0xA6`。

用途：屏蔽某个物理按键，让它不继续输出。  
`state` 为 `1` 表示屏蔽，`0` 表示取消屏蔽。

### 8.6 键盘重映射 remap

ASCII：

```text
.remap(source,target)
```

V2 对应 `CMD 0xA8`。

用途：把某个物理 HID 键映射成另一个 HID 键。  
`target=0` 表示清除该键的重映射。

### 8.7 键盘初始化和禁用

ASCII：

```text
.init()
.disable()
```

V2：

| 功能 | CMD |
|---|---|
| init | `0xA3` |
| disable | `0xA1` |

用途：

- `init`：初始化键盘状态。
- `disable`：禁用键盘相关功能。

## 9. 流式输出

流式输出就是让设备持续把输入数据发回主机。  
模式通常是：

| mode | 含义 |
|---|---|
| `1` | raw，原始输入 |
| `2` | modified，修改后/构造后的输入 |

`period_ms` 是周期，范围通常是 1-1000ms，并会按 USB 轮询间隔对齐。

高频流式数据建议使用较高波特率；V2 文档明确写到部分流式/旁路能力需要 `>= 1M` 波特率。

### 9.1 鼠标按钮流

ASCII：

```text
.buttons([mode[,period_ms]])
```

V2：

```text
CMD 0x02
```

输出鼠标按钮位掩码。位含义：

| bit | 按键 |
|---|---|
| 0 | 左键 |
| 1 | 右键 |
| 2 | 中键 |
| 3 | 侧键1 |
| 4 | 侧键2 |

### 9.2 轴流

ASCII：

```text
.axis([mode[,period_ms]])
```

V2：

```text
CMD 0x01
```

输出 `dx/dy/wheel` 这类轴变化。

### 9.3 完整鼠标流

ASCII：

```text
.mouse([mode[,period_ms]])
```

V2：

```text
CMD 0x0C
```

输出完整鼠标数据：

```text
buttons, dx, dy, wheel, pan, tilt
```

### 9.4 键盘流

ASCII：

```text
.keyboard([mode[,period_ms]])
```

V2：

```text
CMD 0xA5
```

输出修饰键和最多 14 个 HID 键码。

## 10. bypass 旁路模式

`bypass` 是这份文档中特别容易误解的命令。  
这里的 bypass 指的是 MAKCU 设备内部的 USB/HID 转发旁路，不是泛指“绕过安全系统”。

### 10.1 它做什么

开启后，设备会阻止某类端点继续写到 USB，同时把对应的原始输入数据通过串口流式发出来。

官方描述里：

- 鼠标 bypass：阻止鼠标端点发送到 USB，同时启用鼠标流。
- 键盘 bypass：阻止键盘端点发送到 USB，同时启用键盘流。
- 关闭 bypass：恢复 USB 写入，并关闭相关遥测。

### 10.2 ASCII 用法

```text
.bypass()
.bypass(0)
.bypass(1)
.bypass(2)
```

参数：

| mode | 含义 |
|---|---|
| `0` | 关闭，恢复 USB 写入，禁用遥测 |
| `1` | 鼠标旁路，启用 `mouse(1,1)` 并禁用鼠标 USB 写入 |
| `2` | 键盘旁路，启用 `keyboard(1,1)` 并禁用键盘 USB 写入 |

如果没有检测到对应设备，查询时可能返回类似 `no mouse` 或 `no keyboard` 的警告。

### 10.3 V2 用法

```text
CMD 0xB2
payload: [mode:u8]
```

GET：

```text
[0xB2]
```

SET：

```text
[0xB2] [mode:u8]
```

返回：

```text
[0xB2] [status:u8]
```

V2 文档说明旁路模式需要波特率 `>= 1M`。

### 10.4 什么时候用 bypass

适合这些情况：

- 你想读取鼠标或键盘原始 HID 数据，但不希望它继续作为普通 USB 输入输出。
- 你想让主机程序接管数据处理，再决定是否重新注入。
- 你在调试输入设备的原始报告和轮询行为。

不适合这些情况：

- 只是想普通移动鼠标，直接用 `move`/`mo` 就够了。
- 只是想监听鼠标状态，优先考虑 `mouse`、`axis`、`buttons` 流。
- 不想处理高频串口数据，因为 bypass 会带来更多解析和时序要求。

## 11. 设备管理 API

### 11.1 基础信息

ASCII：

```text
.help()
.info()
.version()
.device()
.fault()
```

V2：

| 功能 | CMD | 含义 |
|---|---|---|
| device | `0xB3` | 当前活跃设备类型：无、键盘、鼠标 |
| fault | `0xB5` | 解析失败信息 |
| info | `0xB8` | MAC、温度、RAM、固件、VID/PID、设备名、序列号等 |
| version | `0xBF` | 固件版本 |

### 11.2 重启

ASCII：

```text
.reboot()
```

V2：

```text
CMD 0xBB
```

设备会在返回响应后重启。

### 11.3 序列号 serial

ASCII：

```text
.serial()
.serial("MAKCU001")
.serial(0)
```

V2 对应 `CMD 0xBE`。

用途：

- 查询当前序列号。
- 设置清理后的序列号。
- 用 `0` 重置。

注意：这个设置是持久的，固件更新后仍会保留。官方也说明，如果原设备没有序列号，MAKCU 不允许为它修改序列号。

### 11.4 日志 log

ASCII：

```text
.log([level])
```

V2 对应 `CMD 0xBA`。

`level` 范围 0-5。设置会持续 3 个电源周期，然后自动禁用。

### 11.5 回显 echo

ASCII：

```text
.echo([enable])
```

V2 对应 `CMD 0xB4`。

`enable`：

- `1`：开启回显。
- `0`：关闭回显。

调试时建议开启；写正式程序时可以关闭，减少串口返回噪声。

### 11.6 波特率 baud

ASCII：

```text
.baud()
.baud(921600)
.baud(0)
```

V2 对应 `CMD 0xB1`。

范围：`115200` 到 `4000000`。  
`0` 表示重置为默认 `115200`。

重要：设置后会立即生效，主机程序需要用新波特率重新打开串口。

### 11.7 高速兼容 hs

ASCII：

```text
.hs([enable])
```

V2 对应 `CMD 0xB7`。

用途：USB 高速兼容性设置，适合某些轮询率报告不正确的设备。该设置是持久化的。

### 11.8 LED

ASCII：

```text
.led()
.led(1)
.led(2)
.led(1,0)
.led(1,1)
.led(2,1)
.led(1,3,200)
```

V2 对应 `CMD 0xB9`。

目标：

| target | 含义 |
|---|---|
| `1` | 设备 LED |
| `2` | 主机侧 LED |

模式：

| mode/state | 含义 |
|---|---|
| `0` | 关闭 |
| `1` | 开启 |
| `2` | 慢闪 |
| `3` | 快闪 |

闪烁参数：

- `times`：次数，通常 1-255。
- `delay_ms`：延迟，通常 100-5000ms。

### 11.9 自动释放 release

ASCII：

```text
.release([timer_ms])
```

V2 对应 `CMD 0xBC`。

用途：设置自动释放定时器。到期后释放所有活动锁定、鼠标按键、键盘按键。

参数：

- `0`：禁用。
- `500` 到 `300000`：定时器毫秒数，最长 5 分钟。

### 11.10 虚拟屏幕 screen

ASCII：

```text
.screen()
.screen(1920,1080)
```

V2 对应 `CMD 0xBD`。

用途：设置或查询虚拟屏幕尺寸。`moveto` 会依赖这个坐标系。

## 12. 建议的接入流程

### 12.1 首次调试

1. 用默认 `115200` 波特率打开串口。
2. 发送 `.version()`，确认设备有返回。
3. 发送 `.info()`，查看固件和连接设备信息。
4. 发送 `.device()`，确认当前识别到的是鼠标、键盘还是无设备。
5. 用 `.move(10,0)` 或 `.press("a")` 做最小动作测试。

### 12.2 需要流式或 bypass

1. 先确认普通命令能通。
2. 设置高波特率，例如 `.baud(1000000)` 或更高。
3. 关闭并用新波特率重新打开串口。
4. 开启需要的流，例如 `.mouse(1,1)` 或 `.keyboard(1,1)`。
5. 如需旁路，再使用 `.bypass(1)` 或 `.bypass(2)`。
6. 结束时使用 `.bypass(0)` 恢复 USB 写入。

### 12.3 程序化集成

建议：

- 调试阶段用 ASCII，便于看串口日志。
- 稳定后切到 V2 二进制，便于做严格解析。
- 所有 SET 命令都检查 ACK 或 `status`。
- 对流式数据单独做解析线程或缓冲队列。
- 改波特率后必须重连串口。
- 程序退出前释放按键、关闭 bypass、恢复必要状态。

## 13. 常见坑

| 坑 | 说明 |
|---|---|
| 发送 ASCII 时误加 `km.` | 主机发送命令用 `.move(...)`，不是 `km.move(...)` |
| 忘记解析 `>>>` | ASCII 返回后面有提示符，解析时要处理掉 |
| 关闭 echo 后以为命令没执行 | `echo(0)` 会让很多 SET 命令不再回显 |
| 改 `baud` 后串口“断了” | 波特率立即生效，需要用新波特率重新打开 |
| `wheel(5)` 只滚一下 | 单次滚轮会限制为 ±1 |
| `moveto` 坐标不准 | 先确认 `screen(width,height)` |
| 开流式后数据解析混乱 | 流式响应可能是二进制，不要按纯文本解析 |
| `bypass` 后普通输入没输出 | 这是预期行为，bypass 会禁用对应 USB 写入 |
| V2 多字节数字解析错 | V2 使用小端序 |
| 高频流式丢数据 | 提高波特率，减少文本回显，使用二进制协议 |

## 14. 命令速查

### 14.1 ASCII 鼠标

| 命令 | 作用 |
|---|---|
| `left/right/middle/side1/side2` | 鼠标键查询或设置 |
| `click` | 点击调度 |
| `turbo` | 鼠标连发 |
| `move` | 相对移动 |
| `moveto` | 移动到绝对坐标 |
| `wheel` | 垂直滚轮 |
| `pan` | 水平滚动 |
| `tilt` | 倾斜/z 轴滚动 |
| `getpos` | 获取当前位置 |
| `silent` | 移动并静默左键点击 |
| `mo` | 发送完整原始鼠标帧 |
| `lock_*` | 锁定按钮或轴 |
| `catch_*` | 捕获锁定按钮 |
| `remap_button` | 物理鼠标按钮重映射 |
| `remap_axis` | 物理鼠标轴重映射 |
| `invert_x/invert_y/swap_xy` | 轴反转或交换 |

### 14.2 ASCII 键盘

| 命令 | 作用 |
|---|---|
| `down` | 按下按键 |
| `up` | 释放按键 |
| `press` | 按一下 |
| `isdown` | 查询按键是否按下 |
| `string` | 输入 ASCII 字符串 |
| `mask` | 屏蔽物理按键 |
| `remap` | 键盘 HID 重映射 |
| `init` | 初始化键盘状态 |
| `disable` | 禁用键盘相关功能 |

### 14.3 ASCII 流式

| 命令 | 作用 |
|---|---|
| `buttons` | 鼠标按钮流 |
| `axis` | 鼠标轴流 |
| `mouse` | 完整鼠标流 |
| `keyboard` | 键盘流 |

### 14.4 ASCII 其他

| 命令 | 作用 |
|---|---|
| `help` | 命令列表 |
| `info` | 系统和设备信息 |
| `version` | 固件版本 |
| `device` | 当前活跃设备 |
| `fault` | 解析故障信息 |
| `reboot` | 重启设备 |
| `serial` | 查询/设置/重置序列号 |
| `log` | 日志级别 |
| `echo` | 回显开关 |
| `baud` | 波特率 |
| `bypass` | 旁路模式 |
| `hs` | USB 高速兼容 |
| `led` | LED 控制 |
| `release` | 自动释放定时器 |
| `screen` | 虚拟屏幕尺寸 |

### 14.5 V2 命令字总览

| CMD | 功能 |
|---|---|
| `0x01` | axis stream |
| `0x02` | buttons stream |
| `0x03` | catch |
| `0x04` | click |
| `0x05` | getpos |
| `0x06` | invert_x |
| `0x07` | invert_y |
| `0x08` | left |
| `0x09` | lock |
| `0x0A` | middle |
| `0x0B` | mo |
| `0x0C` | mouse stream |
| `0x0D` | move |
| `0x0E` | moveto |
| `0x0F` | pan |
| `0x10` | remap_button |
| `0x11` | right |
| `0x12` | side1 |
| `0x13` | side2 |
| `0x14` | silent |
| `0x15` | swap_xy |
| `0x16` | tilt |
| `0x17` | turbo |
| `0x18` | wheel |
| `0x19` | remap_axis |
| `0xA1` | keyboard disable |
| `0xA2` | key down |
| `0xA3` | keyboard init |
| `0xA4` | isdown |
| `0xA5` | keyboard stream |
| `0xA6` | key mask |
| `0xA7` | key press |
| `0xA8` | key remap |
| `0xA9` | string |
| `0xAA` | key up |
| `0xB1` | baud |
| `0xB2` | bypass |
| `0xB3` | device |
| `0xB4` | echo |
| `0xB5` | fault |
| `0xB7` | hs |
| `0xB8` | info |
| `0xB9` | led |
| `0xBA` | log |
| `0xBB` | reboot |
| `0xBC` | release |
| `0xBD` | screen |
| `0xBE` | serial |
| `0xBF` | version |

## 15. 一句话总结

先用 ASCII 把串口和设备跑通，再根据性能需求切到 V2。普通控制用 `move/click/press`，监听用 `mouse/keyboard/axis/buttons`，需要阻断 USB 转发并接管原始输入时才考虑 `bypass`。
