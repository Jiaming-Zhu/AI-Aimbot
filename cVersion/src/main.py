import time
import cv2
import numpy as np
import win32api, win32con, win32gui, win32process
import mss
import ctypes
from ctypes import wintypes
import tkinter as tk
from tkinter import ttk
from ultralytics import YOLO

# Mouse5 (XBUTTON2) 的虚拟键码
VK_XBUTTON2 = 0x06


class PIDController:
    def __init__(self, Kp, Ki, Kd):
        self.Kp = Kp
        self.Ki = Ki
        self.Kd = Kd
        self.integral = 0
        self.previous_error = 0
        self.previous_time = time.time()
        self.output = 0

    def compute(self, error):
        current_time = time.time()
        dt = current_time - self.previous_time

        # 防止除零
        if dt <= 0:
            dt = 0.001

        p_term = self.Kp * error
        self.integral += error * dt
        d_term = self.Kd * (error - self.previous_error) / dt

        self.output = p_term + self.Ki * self.integral + d_term
        self.previous_error = error
        self.previous_time = current_time

        return self.output

    def reset(self):
        self.integral = 0
        self.previous_error = 0
        self.previous_time = time.time()
        self.output = 0


class KalmanTracker:
    """卡尔曼滤波目标跟踪器
    
    特性：
    - 4维匀速模型 (x, y, vx, vy)
    - 动态时间步长 (dt)
    - 瞬移检测与自动重置
    - 速度钳制
    - 基于置信度的动态观测噪声
    - 丢帧预测（最长 max_lost_time 秒）
    """
    
    def __init__(self, max_lost_time=0.25, reset_threshold=150, max_speed=2000,
                 process_noise=0.05, measurement_noise=1.0):
        """
        Args:
            max_lost_time: 最大丢失时间（秒），超过则判定目标消失
            reset_threshold: 瞬移重置阈值（像素），观测与预测距离超过此值则重置
            max_speed: 最大速度限制（像素/秒）
            process_noise: 过程噪声系数 Q（灵敏度，越大越跟手）
            measurement_noise: 基础观测噪声 R（平滑度，越大越平滑）
        """
        self.max_lost_time = max_lost_time
        self.reset_threshold = reset_threshold
        self.max_speed = max_speed
        self.process_noise = process_noise
        self.measurement_noise_base = measurement_noise
        
        # 跟踪状态
        self.last_seen_time = None      # 上次看到目标的时间
        self.last_predict_time = None   # 上次预测的时间
        self.is_tracking = False        # 是否正在有效跟踪
        self.tracking_state = "LOST"    # 状态: TRACKING / PREDICTING / LOST
        
        # 卡尔曼滤波器
        self.kf = None
        self._init_kalman()
    
    def _init_kalman(self):
        """初始化卡尔曼滤波器"""
        # 4维状态 [x, y, vx, vy]，2维观测 [x, y]
        self.kf = cv2.KalmanFilter(4, 2)
        
        # 状态转移矩阵（dt 在 predict 时动态更新）
        # [x]     [1 0 dt 0 ] [x]
        # [y]  =  [0 1 0  dt] [y]
        # [vx]    [0 0 1  0 ] [vx]
        # [vy]    [0 0 0  1 ] [vy]
        self.kf.transitionMatrix = np.array([
            [1, 0, 1, 0],
            [0, 1, 0, 1],
            [0, 0, 1, 0],
            [0, 0, 0, 1]
        ], dtype=np.float32)
        
        # 观测矩阵（只能观测位置）
        self.kf.measurementMatrix = np.array([
            [1, 0, 0, 0],
            [0, 1, 0, 0]
        ], dtype=np.float32)
        
        # 过程噪声协方差 Q
        self._update_process_noise()
        
        # 观测噪声协方差 R
        self._update_measurement_noise(1.0)
        
        # 初始状态协方差（初始不确定性较大）
        self.kf.errorCovPost = np.eye(4, dtype=np.float32) * 100
        
        # 初始状态
        self.kf.statePost = np.zeros((4, 1), dtype=np.float32)
    
    def _update_process_noise(self):
        """更新过程噪声 Q"""
        q = self.process_noise
        self.kf.processNoiseCov = np.array([
            [q, 0, 0, 0],
            [0, q, 0, 0],
            [0, 0, q * 2, 0],  # 速度的不确定性更大
            [0, 0, 0, q * 2]
        ], dtype=np.float32)
    
    def _update_measurement_noise(self, confidence):
        """根据置信度更新观测噪声 R
        
        置信度高 → R小（信任检测）
        置信度低 → R大（信任预测）
        """
        # 防止除零，confidence 限制在 [0.1, 1.0]
        conf = max(0.1, min(1.0, confidence))
        r = self.measurement_noise_base / conf
        self.kf.measurementNoiseCov = np.array([
            [r, 0],
            [0, r]
        ], dtype=np.float32)
    
    def _update_transition_matrix(self, dt):
        """更新状态转移矩阵中的时间步长"""
        self.kf.transitionMatrix[0, 2] = dt
        self.kf.transitionMatrix[1, 3] = dt
    
    def _clamp_velocity(self):
        """速度钳制，防止异常高速"""
        state = self.kf.statePost
        vx, vy = state[2, 0], state[3, 0]
        speed = np.sqrt(vx * vx + vy * vy)
        
        if speed > self.max_speed:
            scale = self.max_speed / speed
            self.kf.statePost[2, 0] *= scale
            self.kf.statePost[3, 0] *= scale
    
    def update(self, x, y, confidence=1.0):
        """有检测时更新滤波器
        
        Args:
            x, y: 观测到的目标位置
            confidence: YOLO 置信度
        
        Returns:
            (x, y): 滤波后的位置
        """
        current_time = time.time()
        measurement = np.array([[x], [y]], dtype=np.float32)
        
        # 如果是首次跟踪或已丢失，直接初始化
        if not self.is_tracking or self.tracking_state == "LOST":
            self._reset_to_position(x, y)
            self.is_tracking = True
            self.tracking_state = "TRACKING"
            self.last_seen_time = current_time
            self.last_predict_time = current_time
            return (x, y)
        
        # 计算动态 dt
        dt = current_time - self.last_predict_time
        if dt <= 0:
            dt = 0.001
        self._update_transition_matrix(dt)
        
        # 先预测
        predicted = self.kf.predict()
        pred_x, pred_y = predicted[0, 0], predicted[1, 0]
        
        # 检测瞬移（观测与预测距离过大）
        distance = np.sqrt((x - pred_x) ** 2 + (y - pred_y) ** 2)
        if distance > self.reset_threshold:
            # 目标切换或瞬移，重置滤波器
            self._reset_to_position(x, y)
            self.last_seen_time = current_time
            self.last_predict_time = current_time
            return (x, y)
        
        # 正常更新
        self._update_measurement_noise(confidence)
        self.kf.correct(measurement)
        self._clamp_velocity()
        
        self.last_seen_time = current_time
        self.last_predict_time = current_time
        self.tracking_state = "TRACKING"
        
        state = self.kf.statePost
        return (state[0, 0], state[1, 0])
    
    def predict(self):
        """无检测时预测位置
        
        Returns:
            (x, y): 预测位置，如果超过丢失时间则返回 None
        """
        if not self.is_tracking:
            return None
        
        current_time = time.time()
        
        # 检查是否超过最大丢失时间
        time_since_seen = current_time - self.last_seen_time
        if time_since_seen > self.max_lost_time:
            self.tracking_state = "LOST"
            self.is_tracking = False
            return None
        
        # 计算动态 dt
        dt = current_time - self.last_predict_time
        if dt <= 0:
            dt = 0.001
        self._update_transition_matrix(dt)
        
        # 预测
        predicted = self.kf.predict()
        self._clamp_velocity()
        self.last_predict_time = current_time
        self.tracking_state = "PREDICTING"
        
        return (predicted[0, 0], predicted[1, 0])
    
    def _reset_to_position(self, x, y):
        """重置滤波器到指定位置，速度清零"""
        self.kf.statePost = np.array([[x], [y], [0], [0]], dtype=np.float32)
        self.kf.errorCovPost = np.eye(4, dtype=np.float32) * 100
    
    def reset(self):
        """完全重置跟踪器"""
        self._init_kalman()
        self.is_tracking = False
        self.tracking_state = "LOST"
        self.last_seen_time = None
        self.last_predict_time = None
    
    def set_params(self, process_noise=None, measurement_noise=None):
        """动态调整参数"""
        if process_noise is not None:
            self.process_noise = process_noise
            self._update_process_noise()
        if measurement_noise is not None:
            self.measurement_noise_base = measurement_noise


def get_window_list():
    """获取所有可见窗口列表"""
    windows = []

    def enum_callback(hwnd, _):
        if win32gui.IsWindowVisible(hwnd):
            title = win32gui.GetWindowText(hwnd)
            if title:  # 只获取有标题的窗口
                # 获取进程名
                try:
                    _, pid = win32process.GetWindowThreadProcessId(hwnd)
                    handle = win32api.OpenProcess(0x0400 | 0x0010, False, pid)
                    exe_name = win32process.GetModuleFileNameEx(handle, 0)
                    exe_name = exe_name.split("\\")[-1]
                    win32api.CloseHandle(handle)
                except:
                    exe_name = "Unknown"
                windows.append((hwnd, title, exe_name))
        return True

    win32gui.EnumWindows(enum_callback, None)
    return windows


def select_window():
    """显示窗口列表让用户选择"""
    print("\n" + "=" * 60)
    print("可用窗口列表：")
    print("=" * 60)

    windows = get_window_list()

    for i, (hwnd, title, exe) in enumerate(windows):
        # 截断过长的标题
        display_title = title[:40] + "..." if len(title) > 40 else title
        print(f"  [{i:2d}] {exe:20s} | {display_title}")

    print("=" * 60)

    while True:
        try:
            choice = input("请输入窗口编号: ").strip()
            index = int(choice)
            if 0 <= index < len(windows):
                selected = windows[index]
                print(f"\n已选择: {selected[1]}")
                return selected[0]  # 返回 hwnd
            else:
                print("无效编号，请重新输入")
        except ValueError:
            print("请输入有效数字")


def get_window_rect(hwnd):
    """获取窗口客户区的位置和大小"""
    try:
        # 获取客户区大小
        rect = win32gui.GetClientRect(hwnd)
        width = rect[2] - rect[0]
        height = rect[3] - rect[1]

        # 获取客户区左上角的屏幕坐标
        point = win32gui.ClientToScreen(hwnd, (0, 0))
        left, top = point

        return left, top, width, height
    except:
        return None


def is_window_foreground(hwnd):
    """检查窗口是否在前台"""
    return win32gui.GetForegroundWindow() == hwnd


def is_mouse5_pressed():
    """检查 Mouse5 (前进键) 是否按下"""
    return win32api.GetAsyncKeyState(VK_XBUTTON2) & 0x8000


def detect_yolo(frame, model, center_x, center_y, conf_threshold=0.5):
    """使用 YOLO 检测目标，返回最近目标坐标和所有检测到的目标信息
    
    Args:
        frame: BGR 图像
        model: YOLO 模型
        center_x: 屏幕中心 X 坐标
        center_y: 屏幕中心 Y 坐标
        conf_threshold: 置信度阈值
    
    Returns:
        closest_target: (x, y) 最近目标的中心坐标，或 None
        all_targets: [(cx, cy, (x, y, w, h), conf, cls), ...] 所有目标列表
    """
    # YOLO 推理（不显示输出）
    results = model.predict(frame, conf=conf_threshold, verbose=False)
    
    closest_target = None
    min_dist = float('inf')
    all_targets = []
    
    # 处理检测结果
    for result in results:
        boxes = result.boxes
        if boxes is None:
            continue
            
        for box in boxes:
            # 获取边界框坐标 (x1, y1, x2, y2)
            x1, y1, x2, y2 = box.xyxy[0].cpu().numpy()
            x1, y1, x2, y2 = int(x1), int(y1), int(x2), int(y2)
            
            # 计算宽高和中心点
            w, h = x2 - x1, y2 - y1
            cx = x1 + w // 2
            cy = y1 + h // 2
            
            # 获取置信度和类别
            conf = float(box.conf[0])
            cls = int(box.cls[0])
            
            # 保存目标信息：(中心x, 中心y, 边界框, 置信度, 类别)
            all_targets.append((cx, cy, (x1, y1, w, h), conf, cls))
            
            # 找到离准星最近的目标
            dist = (cx - center_x) ** 2 + (cy - center_y) ** 2
            if dist < min_dist:
                min_dist = dist
                closest_target = (cx, cy)
    
    return closest_target, all_targets


def move_mouse(dx, dy):
    """相对移动鼠标"""
    win32api.mouse_event(win32con.MOUSEEVENTF_MOVE, int(dx), int(dy), 0, 0)


def draw_preview(frame, center_x, center_y, all_targets, closest_target, 
                 tracked_target, tracking_state, aiming_active):
    """在帧上绘制预览信息（含卡尔曼跟踪状态）"""
    preview = frame.copy()

    # 绘制所有检测到的目标框（绿色）
    for target in all_targets:
        cx, cy, (x, y, w, h), conf, cls = target
        # 绘制边界框
        cv2.rectangle(preview, (x, y), (x + w, y + h), (0, 255, 0), 2)
        cv2.circle(preview, (cx, cy), 3, (0, 255, 0), -1)
        # 显示置信度
        label = f"{conf:.2f}"
        cv2.putText(preview, label, (x, y - 5), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (0, 255, 0), 1)

    # 高亮最近的目标（红色）
    if closest_target:
        for target in all_targets:
            cx, cy, (x, y, w, h), conf, cls = target
            if (cx, cy) == closest_target:
                cv2.rectangle(preview, (x, y), (x + w, y + h), (0, 0, 255), 3)
                cv2.circle(preview, (cx, cy), 5, (0, 0, 255), -1)
                # 显示置信度（红色高亮）
                label = f"{conf:.2f}"
                cv2.putText(preview, label, (x, y - 5), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 0, 255), 2)
                break

    # 绘制卡尔曼跟踪点（黄色）
    if tracked_target:
        tx, ty = int(tracked_target[0]), int(tracked_target[1])
        # 画一条线从中心到跟踪点
        cv2.line(preview, (center_x, center_y), (tx, ty), (0, 255, 255), 2)
        # 跟踪点标记
        if tracking_state == "PREDICTING":
            # 预测状态：虚线圆圈
            cv2.circle(preview, (tx, ty), 10, (0, 255, 255), 2)
            cv2.putText(preview, "PRED", (tx + 15, ty), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (0, 255, 255), 1)
        else:
            # 跟踪状态：实心圆
            cv2.circle(preview, (tx, ty), 6, (0, 255, 255), -1)

    # 绘制准星（十字线）
    cross_size = 20
    color = (0, 0, 255) if aiming_active else (255, 255, 255)
    cv2.line(preview, (center_x - cross_size, center_y), (center_x + cross_size, center_y), color, 2)
    cv2.line(preview, (center_x, center_y - cross_size), (center_x, center_y + cross_size), color, 2)

    # 显示状态
    status = "AIMING" if aiming_active else "STANDBY"
    status_color = (0, 0, 255) if aiming_active else (0, 255, 0)
    cv2.putText(preview, status, (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 1, status_color, 2)
    
    # 显示跟踪状态
    track_colors = {"TRACKING": (0, 255, 0), "PREDICTING": (0, 255, 255), "LOST": (128, 128, 128)}
    track_color = track_colors.get(tracking_state, (255, 255, 255))
    cv2.putText(preview, f"Track: {tracking_state}", (10, 60), cv2.FONT_HERSHEY_SIMPLEX, 0.6, track_color, 2)
    cv2.putText(preview, f"Targets: {len(all_targets)}", (10, 85), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255, 255, 255), 2)

    return preview


def draw_performance_info(preview, fps, latency_ms, capture_ms, detect_ms):
    """在预览上绘制性能信息"""
    h = preview.shape[0]
    # 右下角显示性能信息
    cv2.putText(preview, f"FPS: {fps:.1f}", (10, h - 70), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 255), 2)
    cv2.putText(preview, f"Total: {latency_ms:.1f}ms", (10, h - 50), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 255), 2)
    cv2.putText(preview, f"Capture: {capture_ms:.1f}ms", (10, h - 30), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (150, 150, 150), 1)
    cv2.putText(preview, f"Detect: {detect_ms:.1f}ms", (10, h - 10), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (150, 150, 150), 1)
    return preview


def main():
    print("=" * 60)
    print("  PID Aimbot (YOLO)")
    print("  热键: Mouse5 (鼠标前进键) 按住启用自瞄")
    print("  预览窗口: 按 Q 关闭预览，按 ESC 退出程序")
    print("=" * 60)

    # 加载 YOLO 模型
    print("\n正在加载 YOLO 模型...")
    model = YOLO("model/yolo11s.pt")
    print("模型加载完成！")

    # 选择目标窗口
    target_hwnd = select_window()

    # 获取窗口信息
    rect = get_window_rect(target_hwnd)
    if not rect:
        print("无法获取窗口信息！")
        return

    left, top, width, height = rect
    print(f"\n窗口位置: ({left}, {top})")
    print(f"窗口大小: {width} x {height}")

    # 计算中心点
    CENTER_X = width // 2
    CENTER_Y = height // 2
    print(f"中心坐标: ({CENTER_X}, {CENTER_Y})")

    # PID参数（初始值）
    init_kp, init_ki, init_kd = 1.75, 0.1, 0.0
    pid_x = PIDController(Kp=init_kp, Ki=init_ki, Kd=init_kd)
    pid_y = PIDController(Kp=init_kp, Ki=init_ki, Kd=init_kd)

    # 卡尔曼跟踪器（丢失时间上限 0.25 秒）
    tracker = KalmanTracker(
        max_lost_time=0.25,      # 最大丢失时间（秒）
        reset_threshold=150,     # 瞬移重置阈值（像素）
        max_speed=2000,          # 最大速度限制（像素/秒）
        process_noise=0.05,      # 灵敏度 Q
        measurement_noise=1.0    # 平滑度 R
    )

    # 创建截图对象
    sct = mss.mss()

    # ========== 截图区域设置（只截取中心区域，提高帧率） ==========
    # 截图区域大小（越小越快，但检测范围越小）
    CAPTURE_W = 640  # 截图宽度
    CAPTURE_H = 640  # 截图高度
    
    # 预览窗口设置
    PREVIEW_SCALE = 1.0  # 预览窗口缩放比例（截图区域已经很小，不需要再缩放）
    PREVIEW_W = int(CAPTURE_W * PREVIEW_SCALE)
    PREVIEW_H = int(CAPTURE_H * PREVIEW_SCALE)
    show_preview = True
    
    print(f"\n截图区域: {CAPTURE_W} x {CAPTURE_H} (屏幕中心)")
    print(f"游戏窗口: {width} x {height}")

    # 创建预览窗口并设置位置
    cv2.namedWindow("Aimbot Preview", cv2.WINDOW_NORMAL | cv2.WINDOW_KEEPRATIO)
    cv2.resizeWindow("Aimbot Preview", PREVIEW_W, PREVIEW_H)
    cv2.moveWindow("Aimbot Preview", 50, 50)
    cv2.setWindowProperty("Aimbot Preview", cv2.WND_PROP_TOPMOST, 1)

    # ========== 创建 Tkinter 控制面板 ==========
    root = tk.Tk()
    root.title("Aimbot Control")
    root.geometry("320x380")
    root.attributes("-topmost", True)  # 置顶
    root.resizable(False, False)

    # 参数变量
    var_kp = tk.StringVar(value=str(init_kp))
    var_ki = tk.StringVar(value=str(init_ki))
    var_kd = tk.StringVar(value=str(init_kd))
    init_conf = 0.5  # 默认置信度阈值
    var_conf = tk.StringVar(value=str(init_conf))
    conf_threshold = [init_conf]  # 使用列表以便在闭包中修改
    
    # 卡尔曼滤波参数
    init_kalman_q = 0.05   # 灵敏度（过程噪声）
    init_kalman_r = 1.0    # 平滑度（观测噪声）
    var_kalman_q = tk.StringVar(value=str(init_kalman_q))
    var_kalman_r = tk.StringVar(value=str(init_kalman_r))

    # 创建输入框
    frame = ttk.Frame(root, padding="10")
    frame.grid(row=0, column=0, sticky="nsew")

    # PID 参数
    ttk.Label(frame, text="=== PID 参数 ===").grid(row=0, column=0, columnspan=2, pady=(0, 5))
    
    ttk.Label(frame, text="Kp:").grid(row=1, column=0, sticky="e", padx=5, pady=3)
    entry_kp = ttk.Entry(frame, textvariable=var_kp, width=15)
    entry_kp.grid(row=1, column=1, padx=5, pady=3)

    ttk.Label(frame, text="Ki:").grid(row=2, column=0, sticky="e", padx=5, pady=3)
    entry_ki = ttk.Entry(frame, textvariable=var_ki, width=15)
    entry_ki.grid(row=2, column=1, padx=5, pady=3)

    ttk.Label(frame, text="Kd:").grid(row=3, column=0, sticky="e", padx=5, pady=3)
    entry_kd = ttk.Entry(frame, textvariable=var_kd, width=15)
    entry_kd.grid(row=3, column=1, padx=5, pady=3)

    # YOLO 参数
    ttk.Label(frame, text="=== YOLO 参数 ===").grid(row=4, column=0, columnspan=2, pady=(10, 5))
    
    ttk.Label(frame, text="置信度:").grid(row=5, column=0, sticky="e", padx=5, pady=3)
    entry_conf = ttk.Entry(frame, textvariable=var_conf, width=15)
    entry_conf.grid(row=5, column=1, padx=5, pady=3)

    # 卡尔曼滤波参数
    ttk.Label(frame, text="=== 卡尔曼滤波 ===").grid(row=6, column=0, columnspan=2, pady=(10, 5))
    
    ttk.Label(frame, text="灵敏度 Q:").grid(row=7, column=0, sticky="e", padx=5, pady=3)
    entry_kalman_q = ttk.Entry(frame, textvariable=var_kalman_q, width=15)
    entry_kalman_q.grid(row=7, column=1, padx=5, pady=3)
    
    ttk.Label(frame, text="平滑度 R:").grid(row=8, column=0, sticky="e", padx=5, pady=3)
    entry_kalman_r = ttk.Entry(frame, textvariable=var_kalman_r, width=15)
    entry_kalman_r.grid(row=8, column=1, padx=5, pady=3)

    # 状态标签
    status_label = ttk.Label(frame, text="", foreground="green")
    status_label.grid(row=9, column=0, columnspan=2, pady=5)

    def apply_params():
        """应用所有参数"""
        try:
            kp = float(var_kp.get())
            ki = float(var_ki.get())
            kd = float(var_kd.get())
            conf = float(var_conf.get())
            kalman_q = float(var_kalman_q.get())
            kalman_r = float(var_kalman_r.get())
            
            # 验证置信度范围
            if not 0 < conf <= 1:
                status_label.config(text="错误: 置信度必须在 0-1 之间", foreground="red")
                return
            
            # 验证卡尔曼参数
            if kalman_q <= 0 or kalman_r <= 0:
                status_label.config(text="错误: Q和R必须大于0", foreground="red")
                return
            
            pid_x.Kp, pid_x.Ki, pid_x.Kd = kp, ki, kd
            pid_y.Kp, pid_y.Ki, pid_y.Kd = kp, ki, kd
            conf_threshold[0] = conf
            tracker.set_params(process_noise=kalman_q, measurement_noise=kalman_r)
            
            status_label.config(text=f"已应用", foreground="green")
            print(f"参数已更新: Kp={kp}, Ki={ki}, Kd={kd}, Conf={conf}, Q={kalman_q}, R={kalman_r}")
        except ValueError:
            status_label.config(text="错误: 请输入有效数字", foreground="red")

    def print_params():
        """输出所有参数"""
        try:
            kp = float(var_kp.get())
            ki = float(var_ki.get())
            kd = float(var_kd.get())
            conf = float(var_conf.get())
            kalman_q = float(var_kalman_q.get())
            kalman_r = float(var_kalman_r.get())
            print("\n" + "=" * 50)
            print("当前参数:")
            print(f"  PID: Kp={kp}, Ki={ki}, Kd={kd}")
            print(f"  YOLO 置信度: {conf}")
            print(f"  卡尔曼: Q={kalman_q}, R={kalman_r}")
            print("\n复制用代码:")
            print(f"  pid_x = PIDController(Kp={kp}, Ki={ki}, Kd={kd})")
            print(f"  pid_y = PIDController(Kp={kp}, Ki={ki}, Kd={kd})")
            print(f"  conf_threshold = {conf}")
            print(f"  tracker = KalmanTracker(process_noise={kalman_q}, measurement_noise={kalman_r})")
            print("=" * 50 + "\n")
            status_label.config(text="参数已输出到控制台", foreground="blue")
        except ValueError:
            status_label.config(text="错误: 请输入有效数字", foreground="red")

    # 按钮
    btn_frame = ttk.Frame(frame)
    btn_frame.grid(row=10, column=0, columnspan=2, pady=10)

    ttk.Button(btn_frame, text="应用", command=apply_params, width=10).pack(side="left", padx=5)
    ttk.Button(btn_frame, text="输出参数", command=print_params, width=10).pack(side="left", padx=5)

    # 回车键应用参数
    root.bind("<Return>", lambda e: apply_params())

    print("\n自瞄已就绪！按住 Mouse5 启用")
    print("PID控制面板: 输入参数后点击'应用'或按回车")
    print("预览窗口热键: Q=开关预览  ESC=退出")
    print("-" * 60)

    aiming_active = False

    # 性能监控变量
    fps = 0.0
    frame_count = 0
    fps_start_time = time.time()
    latency_ms = 0.0
    capture_ms = 0.0
    detect_ms = 0.0

    try:
        while True:
            loop_start = time.time()

            # 检查窗口是否还存在
            if not win32gui.IsWindow(target_hwnd):
                print("目标窗口已关闭！")
                break

            # 更新窗口位置（窗口可能被移动）
            rect = get_window_rect(target_hwnd)
            if not rect:
                time.sleep(0.1)
                continue

            left, top, width, height = rect

            # 计算截图区域（游戏窗口中心的一小块）
            capture_left = left + (width - CAPTURE_W) // 2
            capture_top = top + (height - CAPTURE_H) // 2

            # 定义截图区域（只截取中心区域）
            monitor = {
                "top": capture_top,
                "left": capture_left,
                "width": CAPTURE_W,
                "height": CAPTURE_H
            }

            # 截取窗口（计时）
            t1 = time.time()
            screenshot = sct.grab(monitor)
            frame = np.array(screenshot)[:, :, :3]
            capture_ms = (time.time() - t1) * 1000

            # 截图区域的中心点
            CENTER_X = CAPTURE_W // 2
            CENTER_Y = CAPTURE_H // 2

            # YOLO 检测目标（计时）
            t2 = time.time()
            closest_target, all_targets = detect_yolo(frame, model, CENTER_X, CENTER_Y, conf_threshold[0])
            detect_ms = (time.time() - t2) * 1000

            # ========== 卡尔曼滤波跟踪 ==========
            tracked_target = None
            target_confidence = 0.5  # 默认置信度
            
            if closest_target:
                # 有检测时：更新卡尔曼滤波器
                # 找到最近目标的置信度
                for t in all_targets:
                    if (t[0], t[1]) == closest_target:
                        target_confidence = t[3]  # conf
                        break
                tracked_target = tracker.update(closest_target[0], closest_target[1], target_confidence)
            else:
                # 无检测时：使用卡尔曼预测
                tracked_target = tracker.predict()

            # 更新 Tkinter 窗口（处理按钮点击等事件）
            try:
                root.update()
            except tk.TclError:
                # Tkinter 窗口被关闭
                print("控制面板已关闭，退出...")
                break

            # 检查是否满足自瞄条件：窗口在前台 + Mouse5 按下
            window_active = is_window_foreground(target_hwnd)
            hotkey_pressed = is_mouse5_pressed()

            if window_active and hotkey_pressed:
                if not aiming_active:
                    aiming_active = True
                    print("自瞄: ON")

                # 使用卡尔曼滤波后的目标位置
                if tracked_target:
                    x, y = tracked_target
                    error_x = x - CENTER_X
                    error_y = y - CENTER_Y
                    dx = pid_x.compute(error_x)
                    dy = pid_y.compute(error_y)
                    # DEBUG: 打印调试信息（可删除）
                    print(f"Target: ({x:.1f}, {y:.1f}), Error: ({error_x:.1f}, {error_y:.1f}), Move: ({dx:.1f}, {dy:.1f})")
                    move_mouse(dx, dy)
                else:
                    # 目标真正消失（超过 0.25s），重置 PID
                    pid_x.reset()
                    pid_y.reset()
            else:
                if aiming_active:
                    aiming_active = False
                    print("自瞄: OFF")
                    pid_x.reset()
                    pid_y.reset()
                    tracker.reset()  # 停止自瞄时重置跟踪器

            # 计算整体延迟和 FPS
            latency_ms = (time.time() - loop_start) * 1000
            frame_count += 1
            elapsed = time.time() - fps_start_time
            if elapsed >= 1.0:  # 每秒更新一次 FPS
                fps = frame_count / elapsed
                frame_count = 0
                fps_start_time = time.time()

            # 显示预览窗口
            if show_preview:
                preview = draw_preview(frame, CENTER_X, CENTER_Y, all_targets, closest_target, 
                                       tracked_target, tracker.tracking_state, aiming_active)
                # 绘制性能信息
                preview = draw_performance_info(preview, fps, latency_ms, capture_ms, detect_ms)
                # 显示预览（不需要缩放，截图区域已经很小）
                cv2.imshow("Aimbot Preview", preview)

            # 处理键盘输入（预览窗口焦点时）
            key = cv2.waitKey(1) & 0xFF
            if key == ord('q'):
                show_preview = not show_preview
                if not show_preview:
                    cv2.destroyWindow("Aimbot Preview")
                else:
                    cv2.namedWindow("Aimbot Preview", cv2.WINDOW_NORMAL | cv2.WINDOW_KEEPRATIO)
                    cv2.resizeWindow("Aimbot Preview", PREVIEW_W, PREVIEW_H)
                    cv2.moveWindow("Aimbot Preview", 50, 50)
                    cv2.setWindowProperty("Aimbot Preview", cv2.WND_PROP_TOPMOST, 1)
                print(f"预览: {'ON' if show_preview else 'OFF'}")
            elif key == 27:  # ESC
                print("\n按下 ESC，退出...")
                break

    except KeyboardInterrupt:
        print("\n\n已退出")
    finally:
        cv2.destroyAllWindows()
        try:
            root.destroy()
        except:
            pass


if __name__ == "__main__":
    main()
