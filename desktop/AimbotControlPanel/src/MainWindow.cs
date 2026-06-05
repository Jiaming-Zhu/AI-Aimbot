using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Win32;

namespace AimbotControlPanel
{
    public sealed class MainWindow : Window
    {
        private readonly AppPaths _paths;
        private readonly RuntimeProcessController _runtimeController = new RuntimeProcessController();
        private RuntimeExecutableInfo _runtimeCore;
        private AimbotConfig _config;
        private List<ModelInfo> _models;
        private string _activeTab = "core";
        private bool _dirty;
        private DispatcherTimer _runtimePollTimer;

        private Grid _root;
        private StackPanel _navPanel;
        private StackPanel _telemetryPanel;
        private ContentControl _contentHost;
        private HudPreview _hudPreview;
        private TextBlock _saveStatus;
        private TextBlock _runtimeStatus;
        private TextBlock _modelStatus;
        private TextBlock _logStatus;
        private TextBlock _indicatorRuntime;
        private TextBlock _indicatorCore;
        private TextBlock _indicatorControl;
        private TextBlock _indicatorMakcu;
        private TextBlock _indicatorModel;
        private TextBlock _indicatorOverlay;
        private TextBlock _indicatorConfig;
        private TextBlock _indicatorLog;
        private Action<int> _pendingHotkeySetter;
        private string _pendingHotkeyLabel;

        public MainWindow()
        {
            _paths = AppPaths.Resolve();
            _runtimeCore = EmbeddedRuntime.ResolveRuntime(_paths);
            _config = ConfigStore.Load(_paths.RuntimeConfigPath);
            _models = ModelScanner.Scan(_paths.RepoRoot);
            _config.ModelPath = ModelScanner.ResolveDefaultModel(_paths.RepoRoot, _config.ModelPath);

            Title = UiText.WindowTitle;
            Width = 1280;
            Height = 800;
            MinWidth = 1050;
            MinHeight = 680;
            WindowStartupLocation = WindowStartupLocation.CenterScreen;
            Background = B("#07070a");
            Foreground = B("#d4d4d8");
            FontFamily = new FontFamily("Segoe UI");

            BuildShell();
            PreviewKeyDown += OnPreviewKeyDown;
            PreviewMouseDown += OnPreviewMouseDown;
            _runtimePollTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
            _runtimePollTimer.Tick += delegate
            {
                _runtimeController.Refresh();
                BuildTelemetry();
                UpdatePreviewAndStatus();
            };
            _runtimePollTimer.Start();
            MarkClean("就绪");
            RefreshAll();
        }

        private void BuildShell()
        {
            _root = new Grid();
            _root.Background = B("#07070a");
            _root.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            _root.RowDefinitions.Add(new RowDefinition { Height = new GridLength(1, GridUnitType.Star) });
            _root.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            Content = _root;

            var header = BuildHeader();
            Grid.SetRow(header, 0);
            _root.Children.Add(header);

            var body = new Grid();
            body.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(260) });
            body.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            body.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(340) });
            Grid.SetRow(body, 1);
            _root.Children.Add(body);

            var sidebar = BuildSidebar();
            Grid.SetColumn(sidebar, 0);
            body.Children.Add(sidebar);

            _contentHost = new ContentControl();
            var contentScroll = new ScrollViewer
            {
                Content = _contentHost,
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                Background = Brushes.Transparent,
                Padding = new Thickness(24, 22, 24, 22)
            };
            Grid.SetColumn(contentScroll, 1);
            body.Children.Add(contentScroll);

            var preview = BuildPreviewPanel();
            Grid.SetColumn(preview, 2);
            body.Children.Add(preview);

            var statusBar = BuildStatusIndicatorBar();
            Grid.SetRow(statusBar, 2);
            _root.Children.Add(statusBar);
        }

        private UIElement BuildHeader()
        {
            var border = new Border
            {
                BorderBrush = B("#1f2937"),
                BorderThickness = new Thickness(0, 0, 0, 1),
                Background = B("#08080d"),
                Padding = new Thickness(22, 14, 22, 14)
            };

            var grid = new Grid();
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            border.Child = grid;

            var titleRow = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            titleRow.Children.Add(new TextBlock
            {
                Text = "[+]",
                FontSize = 18,
                Foreground = B("#22d3ee"),
                Margin = new Thickness(0, 0, 10, 0)
            });
            titleRow.Children.Add(new TextBlock
            {
                Text = "NEXUS",
                FontSize = 20,
                FontWeight = FontWeights.Bold,
                Foreground = Brushes.White
            });
            titleRow.Children.Add(new TextBlock
            {
                Text = "AIMBOT",
                FontSize = 20,
                FontWeight = FontWeights.Light,
                Foreground = B("#22d3ee")
            });
            titleRow.Children.Add(Badge("v2.4.1", "#083344", "#22d3ee", "#155e75"));
            Grid.SetColumn(titleRow, 0);
            grid.Children.Add(titleRow);

            var actions = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            _saveStatus = MonoText("", "#34d399", 12);
            _saveStatus.Margin = new Thickness(0, 0, 12, 0);
            actions.Children.Add(_saveStatus);
            actions.Children.Add(Button(UiText.Save, "#083344", "#22d3ee", SaveConfig));
            actions.Children.Add(Button(UiText.Load, "#171717", "#d4d4d8", ReloadConfig));
            actions.Children.Add(Button(UiText.Reset, "#3f0b17", "#fb7185", ResetConfig));
            Grid.SetColumn(actions, 1);
            grid.Children.Add(actions);

            return border;
        }

        private UIElement BuildSidebar()
        {
            var border = new Border
            {
                Background = B("#050508"),
                BorderBrush = B("#18181b"),
                BorderThickness = new Thickness(0, 0, 1, 0),
                Padding = new Thickness(18)
            };

            var panel = new DockPanel();
            border.Child = panel;

            var navOuter = new StackPanel();
            DockPanel.SetDock(navOuter, Dock.Bottom);
            panel.Children.Add(navOuter);

            _telemetryPanel = new StackPanel();
            panel.Children.Add(_telemetryPanel);

            _navPanel = navOuter;
            BuildNavigation();
            return border;
        }

        private void BuildNavigation()
        {
            _navPanel.Children.Clear();
            _navPanel.Children.Add(NavButton("core", UiText.CoreTab, "01"));
            _navPanel.Children.Add(NavButton("stability", UiText.StabilityTab, "02"));
            _navPanel.Children.Add(NavButton("advanced", UiText.AdvancedTab, "03"));
            _navPanel.Children.Add(NavButton("model", UiText.ModelTab, "04"));
        }

        private UIElement BuildPreviewPanel()
        {
            var border = new Border
            {
                Background = B("#050508"),
                BorderBrush = B("#18181b"),
                BorderThickness = new Thickness(1, 0, 0, 0),
                Padding = new Thickness(22)
            };
            var stack = new StackPanel();
            border.Child = stack;

            var title = new StackPanel { Orientation = Orientation.Horizontal };
            title.Children.Add(MonoText("[HUD]", "#22d3ee", 12));
            var label = MonoText(" HUD 预览", "#a1a1aa", 12);
            label.FontWeight = FontWeights.Bold;
            title.Children.Add(label);
            stack.Children.Add(title);

            _hudPreview = new HudPreview();
            _hudPreview.Height = 240;
            _hudPreview.Margin = new Thickness(0, 14, 0, 18);
            stack.Children.Add(_hudPreview);

            stack.Children.Add(SectionTitle("图例", "#71717a"));
            stack.Children.Add(LegendRow("#34d399", "ID n 稳定", "正常跟踪"));
            stack.Children.Add(LegendRow("#fbbf24", "ID n 低置信", "低置信更新"));
            stack.Children.Add(LegendRow("#fb7185", "ID n 丢失", "预测保持"));

            stack.Children.Add(new Border { Height = 18, Background = Brushes.Transparent });
            stack.Children.Add(SectionTitle("运行状态", "#71717a"));
            _runtimeStatus = MonoText("", "#d4d4d8", 12);
            _modelStatus = MonoText("", "#d4d4d8", 11);
            _modelStatus.TextWrapping = TextWrapping.Wrap;
            stack.Children.Add(_runtimeStatus);
            stack.Children.Add(_modelStatus);

            var row = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 14, 0, 0) };
            row.Children.Add(Button("启动", "#052e2b", "#34d399", StartRuntime));
            row.Children.Add(Button("停止", "#3f0b17", "#fb7185", StopRuntime));
            stack.Children.Add(row);

            return border;
        }

        private void RefreshAll()
        {
            BuildTelemetry();
            BuildNavigation();
            BuildActiveTab();
            UpdatePreviewAndStatus();
        }

        private void BuildTelemetry()
        {
            _telemetryPanel.Children.Clear();
            _telemetryPanel.Children.Add(SidebarGroupTitle("遥测", "#d946ef"));
            _telemetryPanel.Children.Add(StatusRow("进程", RuntimeProcessController.FormatStatus(_runtimeController.State), IsRuntimeRunning() ? "#34d399" : "#71717a"));
            _telemetryPanel.Children.Add(StatusRow("模型数", _models.Count.ToString(), "#22d3ee"));
            _telemetryPanel.Children.Add(StatusRow("配置", _dirty ? UiText.Unsaved : File.Exists(_paths.RuntimeConfigPath) ? "已保存" : "默认值", _dirty ? "#fbbf24" : "#e5e7eb"));

            _telemetryPanel.Children.Add(new Border { Height = 24, Background = Brushes.Transparent });
            _telemetryPanel.Children.Add(SidebarGroupTitle("子系统", "#22d3ee"));
            _telemetryPanel.Children.Add(StatusRow("瞄准", _config.AimbotEnabled ? "启用" : "禁用", _config.AimbotEnabled ? "#22d3ee" : "#71717a"));
            _telemetryPanel.Children.Add(StatusRow("目标锁定", "固定 ID", "#34d399"));
            _telemetryPanel.Children.Add(StatusRow("滤波", AimFilterModeName(_config.AimFilterMode), AimFilterModeColor(_config.AimFilterMode)));
            _telemetryPanel.Children.Add(StatusRow("模型", CurrentModelName(), "#a78bfa"));
            _telemetryPanel.Children.Add(StatusRow("控制", ControlOutputSummary(), _config.ControlBackend == 1 ? "#34d399" : "#a1a1aa"));
        }

        private void BuildActiveTab()
        {
            if (_activeTab == "core")
            {
                _contentHost.Content = BuildCoreTab();
            }
            else if (_activeTab == "stability")
            {
                _contentHost.Content = BuildStabilityTab();
            }
            else if (_activeTab == "advanced")
            {
                _contentHost.Content = BuildAdvancedTab();
            }
            else
            {
                _contentHost.Content = BuildModelTab();
            }
        }

        private UIElement BuildCoreTab()
        {
            var stack = ContentStack();
            stack.Children.Add(ControlGroup("通用设置",
                Toggle("启用瞄准", "总开关，关闭后不会移动鼠标", _config.AimbotEnabled, delegate(bool v) { _config.AimbotEnabled = v; }),
                Toggle("要求游戏窗口在前台", "只有游戏窗口获得焦点时才允许瞄准", _config.RequireForeground, delegate(bool v) { _config.RequireForeground = v; })));

            stack.Children.Add(ControlGroup("目标参数",
                HotkeyCapture("激活按键", "按住该按键时才输出瞄准控制，松开后停止移动鼠标", _config.AimbotHotkey, delegate(int v) { _config.AimbotHotkey = v; }),
                Toggle("自动扳机", "按住扳机按键时启动跟踪，目标进入 deadzone 后按下左键", _config.AutoFireEnabled, delegate(bool v) { _config.AutoFireEnabled = v; }),
                HotkeyCapture("扳机按键", "默认鼠标中键，按住后同时启动跟踪和自动左键", _config.AutoFireHotkey, delegate(int v) { _config.AutoFireHotkey = v; }),
                Combo("目标选择方式", "多个目标同时出现时的优先级", TargetModeItems(), _config.TargetSelectionMode, delegate(int v) { _config.TargetSelectionMode = v; }),
                Slider("瞄准点 Y 偏移", "0 = 顶部，0.5 = 中心，1 = 底部", _config.AimOffsetY, 0, 1, 0.05, "", delegate(double v) { _config.AimOffsetY = (float)v; }),
                Slider("目标类别过滤", "限制可被锁定的目标类别", _config.TargetClassFilter, -1, 10, 1, "", delegate(double v) { _config.TargetClassFilter = (int)Math.Round(v); })));

            stack.Children.Add(ControlGroup("画面叠加显示",
                Toggle("显示识别框", "在屏幕 overlay 上绘制模型检测框和跟踪框", _config.ShowBox, delegate(bool v) { _config.ShowBox = v; }),
                Toggle("显示目标连线", "从屏幕中心到当前目标瞄准点画线，方便观察锁定对象", _config.ShowLine, delegate(bool v) { _config.ShowLine = v; }),
                Toggle("显示中心准星", "在屏幕中心绘制参考准星，只影响 overlay 显示", _config.ShowFov, delegate(bool v) { _config.ShowFov = v; }),
                Toggle("显示检测范围", "显示当前用于检测和瞄准的中心区域范围", _config.ShowDetectionRange, delegate(bool v) { _config.ShowDetectionRange = v; }),
                Toggle("显示跟踪信息", "显示目标 ID、锁定状态、置信度等调试信息", _config.ShowTrackingInfo, delegate(bool v) { _config.ShowTrackingInfo = v; }),
                Slider("范围框大小", "屏幕中心检测范围框的显示尺寸，单位为像素", _config.DetectionRangePx, 100, 1000, 10, "px", delegate(double v) { _config.DetectionRangePx = (int)Math.Round(v); }),
                Toggle("显示帧率", "在 overlay 上显示实时 FPS 和运行状态", _config.ShowFps, delegate(bool v) { _config.ShowFps = v; }),
                Toggle("垂直同步", "让 overlay 跟随显示器刷新", _config.VsyncEnabled, delegate(bool v) { _config.VsyncEnabled = v; })));

            return stack;
        }

        private UIElement BuildStabilityTab()
        {
            var stack = ContentStack();
            stack.Children.Add(ControlGroup("高频控制输出",
                Toggle("高频控制循环", "让鼠标输出独立于 YOLO 检测帧率", _config.ControlLoopEnabled, delegate(bool v) { _config.ControlLoopEnabled = v; }),
                Slider("平滑度", "0 = 纯 PID；越高路径步数越多、移动更丝滑", _config.AimSmoothness, 0, 100, 1, "", delegate(double v) { _config.AimSmoothness = (int)Math.Round(v); }),
                Slider("最大启动误差", "目标太远时不直接强拉；0 表示关闭", _config.LockStartMaxErrorPx, 0, 640, 10, "px", delegate(double v) { _config.LockStartMaxErrorPx = (float)v; })));

            stack.Children.Add(ControlGroup("目标关联逻辑",
                Toggle("低置信更新", "低置信框只更新已有目标，不新建锁定", _config.TrackerLowConfThreshold > 0, delegate(bool v) { _config.TrackerLowConfThreshold = v ? Math.Max(_config.TrackerLowConfThreshold, 0.10f) : 0.0f; }),
                Toggle("瞄准时严格锁定", "按住热键时避免切换到其他目标", _config.TrackerStrictLock, delegate(bool v) { _config.TrackerStrictLock = v; }),
                Toggle("松开后才重新捕获", "目标丢失超时后，必须松开热键再锁新目标", _config.TrackerRequireReleaseToReacquire, delegate(bool v) { _config.TrackerRequireReleaseToReacquire = v; })));

            stack.Children.Add(ControlGroup("距离与时间",
                Slider("低置信阈值", "低置信框用于延续已有目标", _config.TrackerLowConfThreshold, 0, 0.5, 0.01, "", delegate(double v) { _config.TrackerLowConfThreshold = (float)v; }),
                Slider("匹配距离", "同一目标跨帧关联的最大像素距离", _config.TrackerMatchDistance, 10, 240, 5, "px", delegate(double v) { _config.TrackerMatchDistance = (float)v; }),
                Slider("丢失保持时间", "识别短暂闪烁时继续保持锁定", _config.TrackerMaxLostTime, 0, 2.0, 0.01, "s", delegate(double v) { _config.TrackerMaxLostTime = (float)v; }),
                Slider("当前目标加成", "给当前锁定目标的分数加成", _config.TrackerActiveBonus, 0, 2.0, 0.01, "", delegate(double v) { _config.TrackerActiveBonus = (float)v; }),
                Slider("切换门槛", "新目标需要超过当前目标的幅度", _config.TrackerSwitchMargin, 0, 1.0, 0.01, "", delegate(double v) { _config.TrackerSwitchMargin = (float)v; }),
                Slider("控制死区", "误差在圆形死区内时不输出鼠标移动", _config.TrackerDeadzonePercent, 0, 100, 1, "%", delegate(double v) { _config.TrackerDeadzonePercent = (float)v; })));

            return stack;
        }

        private UIElement BuildAdvancedTab()
        {
            var stack = ContentStack();
            stack.Children.Add(ControlGroup("PID 控制器",
                Slider("Kp 比例项", "距离误差的即时响应强度", _config.PidKp, 0, 5, 0.01, "", delegate(double v) { _config.PidKp = (float)v; }),
                Slider("Ki 积分项", "修正长期静态误差", _config.PidKi, 0, 1, 0.001, "", delegate(double v) { _config.PidKi = (float)v; }),
                Slider("Kd 微分项", "抑制过冲和抖动", _config.PidKd, 0, 2, 0.01, "", delegate(double v) { _config.PidKd = (float)v; }),
                Slider("最大积分", "积分抗饱和上限", _config.PidMaxIntegral, 0, 150, 1, "", delegate(double v) { _config.PidMaxIntegral = (float)v; }),
                Slider("最大输出", "每帧最大鼠标移动量", _config.PidMaxOutput, 1, 250, 1, "px", delegate(double v) { _config.PidMaxOutput = (float)v; })));

            stack.Children.Add(ControlGroup("瞄准点滤波",
                Combo("滤波模式", "关闭 / One Euro / Kalman 三选一；目标锁定始终使用固定 ID 逻辑", AimFilterModeItems(), ConfigStore.NormalizeAimFilterMode(_config.AimFilterMode), delegate(int v)
                {
                    _config.AimFilterMode = ConfigStore.NormalizeAimFilterMode(v);
                    _config.OneEuroEnabled = _config.AimFilterMode == 1;
                    _config.RobustTrackingEnabled = true;
                })));

            stack.Children.Add(ControlGroup("卡尔曼滤波",
                Slider("过程噪声 Q", "越高越灵敏", _config.KalmanProcessNoise, 0.001, 0.5, 0.001, "", delegate(double v) { _config.KalmanProcessNoise = (float)v; }),
                Slider("测量噪声 R", "越高越平滑但延迟更大", _config.KalmanMeasurementNoise, 0.01, 5.0, 0.01, "", delegate(double v) { _config.KalmanMeasurementNoise = (float)v; }),
                Slider("最大丢失时间", "目标丢失后最多预测多久", _config.KalmanMaxLostTime, 0, 5, 0.01, "s", delegate(double v) { _config.KalmanMaxLostTime = (float)v; }),
                Slider("重置阈值", "位置误差超过该值后重置滤波器", _config.KalmanResetThreshold, 10, 600, 10, "px", delegate(double v) { _config.KalmanResetThreshold = (float)v; }),
                Slider("最大速度限制", "预测速度上限", _config.KalmanMaxSpeed, 100, 4000, 50, "px/s", delegate(double v) { _config.KalmanMaxSpeed = (float)v; })));

            stack.Children.Add(ControlGroup("One Euro 滤波",
                Slider("最小截止频率", "基础滤波强度", _config.OneEuroMinCutoff, 0.01, 10, 0.01, "", delegate(double v) { _config.OneEuroMinCutoff = (float)v; }),
                Slider("Beta 系数", "速度响应系数", _config.OneEuroBeta, 0.001, 0.5, 0.001, "", delegate(double v) { _config.OneEuroBeta = (float)v; }),
                Slider("导数截止频率", "导数平滑强度", _config.OneEuroDCutoff, 0.1, 10, 0.1, "", delegate(double v) { _config.OneEuroDCutoff = (float)v; })));

            stack.Children.Add(ControlGroup("贝塞尔鼠标轨迹",
                Toggle("启用贝塞尔轨迹", "开启后路径会按曲线拆点；关闭则按直线拆点", _config.BezierEnabled, delegate(bool v) { _config.BezierEnabled = v; }),
                Slider("曲线强度", "相对直线的偏移程度", _config.BezierCurveStrength, 0, 1, 0.01, "", delegate(double v) { _config.BezierCurveStrength = (float)v; }),
                Toggle("调试控制日志", "记录目标、轨迹和鼠标输出细节", _config.DebugControlOutput, delegate(bool v) { _config.DebugControlOutput = v; }),
                Toggle("性能分段日志", "按阶段记录每帧耗时", _config.DebugTimingOutput, delegate(bool v) { _config.DebugTimingOutput = v; })));

            stack.Children.Add(ControlGroup("推理与检测",
                Slider("置信度阈值", "过滤低置信度检测框", _config.ConfThreshold, 0.01, 1, 0.01, "", delegate(double v) { _config.ConfThreshold = (float)v; }),
                Slider("IoU 阈值 (NMS)", "控制重叠检测框合并", _config.IouThreshold, 0.01, 1, 0.01, "", delegate(double v) { _config.IouThreshold = (float)v; }),
                Toggle("类别无关 NMS", "忽略类别合并重叠框", _config.AgnosticNms, delegate(bool v) { _config.AgnosticNms = v; })));

            stack.Children.Add(ControlGroup("控制通道 / MAKCU",
                Combo("输出方式", "Win32 使用系统鼠标事件；MAKCU 通过串口设备输出", ControlBackendItems(), _config.ControlBackend, delegate(int v) { _config.ControlBackend = v; }),
                TextField("串口号", "例如 COM3；MAKCU 模式必须填写", _config.MakcuPort, delegate(string v) { _config.MakcuPort = v.Trim(); }),
                Combo("波特率", "MAKCU 串口通信速度", MakcuBaudItems(), _config.MakcuBaud, delegate(int v) { _config.MakcuBaud = v; }),
                MakcuProtocolSelector(),
                Slider("移动分段", "将一次移动拆成多个串口输出片段", _config.MakcuMoveSegments, 1, 16, 1, "", delegate(double v) { _config.MakcuMoveSegments = (int)Math.Round(v); }),
                Slider("重连间隔", "MAKCU 连接失败后的重试间隔", _config.MakcuReconnectIntervalMs, 100, 10000, 100, "ms", delegate(double v) { _config.MakcuReconnectIntervalMs = (int)Math.Round(v); }),
                Toggle("失败回退 Win32", "MAKCU 不可用时允许回退到 Win32 鼠标输出", _config.MakcuFallbackToWin32, delegate(bool v) { _config.MakcuFallbackToWin32 = v; }),
                Toggle("IO 日志", "记录 MAKCU 串口收发日志，便于调试", _config.MakcuLogIo, delegate(bool v) { _config.MakcuLogIo = v; }),
                MakcuConnectionCard()));

            return stack;
        }

        private UIElement BuildModelTab()
        {
            var stack = ContentStack();
            var modelPanel = new StackPanel();
            modelPanel.Children.Add(ModelSelectorCard());
            modelPanel.Children.Add(RuntimeCard());
            modelPanel.Children.Add(PathCard());
            stack.Children.Add(modelPanel);
            return stack;
        }

        private UIElement ModelSelectorCard()
        {
            var card = Card();
            var stack = new StackPanel();
            card.Child = stack;

            stack.Children.Add(CardTitle("模型管理", "选择运行端使用的 TensorRT engine 模型"));

            var list = new StackPanel { Margin = new Thickness(0, 14, 0, 10) };
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var preferred = ModelScanner.ResolveDefaultModel(_paths.RepoRoot, "");
            if (!string.IsNullOrEmpty(preferred) && File.Exists(preferred))
            {
                list.Children.Add(ModelChoiceCard("推荐", preferred, IsSelectedModel(preferred), true));
                seen.Add(Path.GetFullPath(preferred));
            }
            foreach (var model in _models)
            {
                var full = Path.GetFullPath(model.FullPath);
                if (seen.Add(full))
                {
                    list.Children.Add(ModelChoiceCard("可用", model.FullPath, IsSelectedModel(model.FullPath), false));
                }
            }
            if (!string.IsNullOrEmpty(_config.ModelPath) && !ContainsModel(_config.ModelPath))
            {
                list.Children.Add(ModelChoiceCard("自定义", _config.ModelPath, true, false));
            }
            if (list.Children.Count == 0)
            {
                list.Children.Add(Description("没有在 models 或 cVersion build 模型目录中找到 .engine 文件。"));
            }
            stack.Children.Add(list);

            var pathText = MonoText("当前选择：" + ShortenPath(_config.ModelPath), "#a1a1aa", 11);
            pathText.TextWrapping = TextWrapping.Wrap;
            stack.Children.Add(pathText);

            var row = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 14, 0, 0) };
            row.Children.Add(Button("刷新", "#111827", "#d4d4d8", delegate
            {
                _models = ModelScanner.Scan(_paths.RepoRoot);
                BuildActiveTab();
                UpdatePreviewAndStatus();
            }));
            row.Children.Add(Button("浏览", "#111827", "#a78bfa", BrowseModel));
            row.Children.Add(Button("保存模型", "#083344", "#22d3ee", SaveConfig));
            stack.Children.Add(row);

            return card;
        }

        private UIElement ModelChoiceCard(string label, string path, bool selected, bool preferred)
        {
            var border = new Border
            {
                Background = selected ? B("#081f2a") : B("#08080d"),
                BorderBrush = selected ? B("#22d3ee") : preferred ? B("#155e75") : B("#27272a"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12),
                Margin = new Thickness(0, 0, 0, 8),
                Cursor = Cursors.Hand
            };

            var grid = new Grid();
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            border.Child = grid;

            var left = new StackPanel();
            var name = Path.GetFileName(path);
            var title = CardLabel(name, selected ? "#67e8f9" : "#e5e7eb");
            left.Children.Add(title);
            left.Children.Add(Description(path));
            grid.Children.Add(left);

            var badgeText = selected ? "已选择" : preferred ? "H-PRE" : label;
            var badge = MonoBadge(badgeText, selected ? "#083344" : "#111827", selected ? "#22d3ee" : "#a1a1aa", "#27272a");
            Grid.SetColumn(badge, 1);
            grid.Children.Add(badge);

            border.MouseLeftButtonUp += delegate
            {
                _config.ModelPath = path;
                MarkDirty("MODEL UNSAVED");
                BuildActiveTab();
                UpdatePreviewAndStatus();
                BuildTelemetry();
            };
            return border;
        }

        private UIElement RuntimeCard()
        {
            var card = Card();
            var stack = new StackPanel();
            card.Child = stack;
            stack.Children.Add(CardTitle("运行控制", "启动或停止 C++ overlay / 推理核心"));

            var row = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 14, 0, 0) };
            row.Children.Add(Button(UiText.StartAimbot, "#052e2b", "#34d399", StartRuntime));
            row.Children.Add(Button(UiText.StopAimbot, "#3f0b17", "#fb7185", StopRuntime));
            row.Children.Add(Button("刷新状态", "#111827", "#d4d4d8", delegate { RefreshAll(); }));
            stack.Children.Add(row);

            var note = MonoText("必须点击“保存”才会写入配置。选择的模型会在下次启动运行端时生效。", "#71717a", 11);
            note.TextWrapping = TextWrapping.Wrap;
            note.Margin = new Thickness(0, 12, 0, 0);
            stack.Children.Add(note);

            _logStatus = MonoText(UiText.RuntimeNotStarted, "#71717a", 11);
            _logStatus.TextWrapping = TextWrapping.Wrap;
            _logStatus.Margin = new Thickness(0, 10, 0, 0);
            stack.Children.Add(_logStatus);
            return card;
        }

        private UIElement PathCard()
        {
            var card = Card();
            var stack = new StackPanel();
            card.Child = stack;
            stack.Children.Add(CardTitle("路径", ""));
            stack.Children.Add(PathLine("仓库", _paths.RepoRoot));
            stack.Children.Add(PathLine("配置", _paths.RuntimeConfigPath));
            stack.Children.Add(PathLine("运行端", _paths.RuntimeExePath));
            stack.Children.Add(PathLine("核心版本", RuntimeStatusInspector.DescribeRuntimeCore(_runtimeCore).Text));
            stack.Children.Add(PathLine("内置运行核心缓存", _paths.RuntimeCacheDir));
            return card;
        }

        private void SaveConfig()
        {
            ConfigStore.Save(_paths.RuntimeConfigPath, _config);
            MarkClean("已保存");
            BuildTelemetry();
            UpdatePreviewAndStatus();
        }

        private void ReloadConfig()
        {
            _config = ConfigStore.Load(_paths.RuntimeConfigPath);
            _config.ModelPath = ModelScanner.ResolveDefaultModel(_paths.RepoRoot, _config.ModelPath);
            MarkClean("已加载");
            RefreshAll();
        }

        private void ResetConfig()
        {
            _config = AimbotConfig.CreateDefault();
            _config.ModelPath = ModelScanner.ResolveDefaultModel(_paths.RepoRoot, _config.ModelPath);
            MarkDirty("已重置 - 未保存");
            RefreshAll();
        }

        private void MarkDirty()
        {
            MarkDirty(UiText.Unsaved);
        }

        private void MarkDirty(string text)
        {
            _dirty = true;
            if (_saveStatus != null)
            {
                _saveStatus.Text = text;
                _saveStatus.Foreground = B("#fbbf24");
            }
        }

        private void MarkClean(string text)
        {
            _dirty = false;
            if (_saveStatus != null)
            {
                _saveStatus.Text = text;
                _saveStatus.Foreground = B("#34d399");
            }
        }

        private void BrowseModel()
        {
            var dialog = new OpenFileDialog();
            dialog.Title = "Select TensorRT engine";
            dialog.Filter = "TensorRT Engine (*.engine)|*.engine|All files (*.*)|*.*";
            dialog.InitialDirectory = Directory.Exists(Path.Combine(_paths.RepoRoot, "models"))
                ? Path.Combine(_paths.RepoRoot, "models")
                : _paths.RepoRoot;
            if (dialog.ShowDialog(this) == true)
            {
                _config.ModelPath = dialog.FileName;
                if (!ContainsModel(dialog.FileName))
                {
                    _models.Add(new ModelInfo(dialog.FileName, Path.GetDirectoryName(dialog.FileName) ?? ""));
                }
                MarkDirty("模型未保存");
                BuildActiveTab();
                UpdatePreviewAndStatus();
                BuildTelemetry();
            }
        }

        private void StartRuntime()
        {
            SaveConfig();
            _runtimeCore = EmbeddedRuntime.ResolveRuntime(_paths);
            var runtimeExePath = _runtimeCore.ExecutablePath;
            if (!File.Exists(runtimeExePath))
            {
                MessageBox.Show(this, "找不到运行核心：" + runtimeExePath, "运行核心缺失", MessageBoxButton.OK, MessageBoxImage.Warning);
                return;
            }

            var logPaths = RuntimeLogPaths.Create(_paths.PanelLogDir, DateTime.Now);
            var psi = RuntimeLauncher.CreateDirectStartInfo(
                runtimeExePath,
                _config.ModelPath,
                _paths.RuntimeConfigPath,
                logPaths.DirectoryPath,
                logPaths.RuntimeLogPath,
                logPaths.StdoutLatestPath,
                logPaths.StderrLatestPath,
                _paths.RepoRoot);

            _runtimeController.Start(psi, logPaths);
            _saveStatus.Text = UiText.RuntimeStarting;
            RefreshAll();
        }

        private void StopRuntime()
        {
            if (!_runtimeController.IsRuntimeRunning())
            {
                _runtimeController.MarkStopped();
                _runtimeController.Refresh();
                _saveStatus.Text = UiText.RuntimeStopped;
                RefreshAll();
                return;
            }

            _runtimeController.StopOwnedRuntime();
            var remaining = _runtimeController.RuntimeProcessCount();
            if (remaining > 0 &&
                MessageBox.Show(this, "仍检测到 " + remaining + " 个 AI_Aimbot_CPP 进程，是否一并停止？", "停止运行核心", MessageBoxButton.YesNo, MessageBoxImage.Question) == MessageBoxResult.Yes)
            {
                _runtimeController.StopAllRuntimeProcesses();
            }
            _runtimeController.MarkStopped();
            _runtimeController.Refresh();
            _saveStatus.Text = UiText.RuntimeStopped;
            RefreshAll();
        }

        private void ConnectMakcu()
        {
            _config.ControlBackend = 1;
            SaveConfig();
            if (_runtimeController.IsRuntimeRunning())
            {
                _saveStatus.Text = "MAKCU 连接配置已发送";
                RefreshAll();
                return;
            }

            StartRuntime();
        }

        private void TestMakcuBackendMove()
        {
            _config.RequestMakcuBackendTestMove(20, 0);
            SaveConfig();
            if (_runtimeController.IsRuntimeRunning())
            {
                _saveStatus.Text = "MAKCU 后台测试移动已发送";
                RefreshAll();
                return;
            }

            StartRuntime();
        }

        protected override void OnClosing(CancelEventArgs e)
        {
            if (_runtimePollTimer != null)
            {
                _runtimePollTimer.Stop();
            }
            _runtimeController.StopForApplicationExit();
            base.OnClosing(e);
        }

        private UIElement ControlGroup(string title, params UIElement[] children)
        {
            var outer = new StackPanel { Margin = new Thickness(0, 0, 0, 22) };
            outer.Children.Add(SectionTitle(title, "#d4d4d8"));
            var grid = new UniformGrid { Columns = 2 };
            foreach (var child in children)
            {
                grid.Children.Add(child);
            }
            outer.Children.Add(grid);
            return outer;
        }

        private UIElement Toggle(string label, string description, bool value, Action<bool> setter)
        {
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            card.Cursor = Cursors.Hand;
            card.BorderBrush = value ? B("#155e75") : B("#27272a");
            card.Background = value ? B("#08131a") : B("#0b0b10");
            var grid = new Grid();
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            card.Child = grid;

            var text = new StackPanel();
            text.Children.Add(LabelWithHelp(label, value ? "#67e8f9" : "#d4d4d8", description));
            if (!string.IsNullOrEmpty(description))
            {
                text.Children.Add(Description(description));
            }
            grid.Children.Add(text);

            var switchOuter = new Border
            {
                Width = 42,
                Height = 22,
                CornerRadius = new CornerRadius(11),
                Background = value ? B("#083344") : B("#18181b"),
                BorderBrush = value ? B("#22d3ee") : B("#3f3f46"),
                BorderThickness = new Thickness(1),
                VerticalAlignment = VerticalAlignment.Top,
                Margin = new Thickness(12, 2, 0, 0)
            };
            var knob = new Border
            {
                Width = 14,
                Height = 14,
                CornerRadius = new CornerRadius(7),
                Background = value ? B("#67e8f9") : B("#71717a"),
                HorizontalAlignment = value ? HorizontalAlignment.Right : HorizontalAlignment.Left,
                Margin = new Thickness(4)
            };
            switchOuter.Child = knob;
            Grid.SetColumn(switchOuter, 1);
            grid.Children.Add(switchOuter);

            card.MouseLeftButtonUp += delegate
            {
                setter(!value);
                MarkDirty();
                BuildActiveTab();
                BuildTelemetry();
                UpdatePreviewAndStatus();
            };
            return card;
        }

        private UIElement HotkeyCapture(string label, string description, int value, Action<int> setter)
        {
            var waiting = _pendingHotkeySetter != null && _pendingHotkeyLabel == label;
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            card.BorderBrush = waiting ? B("#fbbf24") : B("#27272a");
            card.Background = waiting ? B("#171308") : B("#0b0b10");

            var stack = new StackPanel();
            card.Child = stack;

            var header = new Grid();
            header.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            header.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            header.Children.Add(LabelWithHelp(label, waiting ? "#fde68a" : "#d4d4d8", description));
            var badge = MonoBadge(waiting ? "WAITING..." : HotkeyName(value),
                waiting ? "#422006" : "#111827",
                waiting ? "#fde68a" : "#93c5fd",
                waiting ? "#f59e0b" : "#1d4ed8");
            Grid.SetColumn(badge, 1);
            header.Children.Add(badge);
            stack.Children.Add(header);

            if (!string.IsNullOrEmpty(description))
            {
                stack.Children.Add(Description(description));
            }

            var row = new WrapPanel { Margin = new Thickness(0, 12, 0, 0) };
            var setButton = Button(waiting ? "等待输入..." : "设置", waiting ? "#422006" : "#082f49", waiting ? "#fde68a" : "#7dd3fc", delegate
            {
                BeginHotkeyCapture(label, setter);
            });
            setButton.Margin = new Thickness(0, 0, 8, 8);
            row.Children.Add(setButton);

            var clearButton = Button("清除", "#171717", "#a1a1aa", delegate
            {
                ClearHotkeyCapture();
                setter(0);
                MarkDirty();
                BuildActiveTab();
                BuildTelemetry();
                UpdatePreviewAndStatus();
            });
            clearButton.Margin = new Thickness(0, 0, 8, 8);
            row.Children.Add(clearButton);
            stack.Children.Add(row);
            return card;
        }

        private void BeginHotkeyCapture(string label, Action<int> setter)
        {
            _pendingHotkeyLabel = label;
            _pendingHotkeySetter = setter;
            Focus();
            BuildActiveTab();
        }

        private void ClearHotkeyCapture()
        {
            _pendingHotkeyLabel = null;
            _pendingHotkeySetter = null;
        }

        private void CompleteHotkeyCapture(int vkCode)
        {
            var setter = _pendingHotkeySetter;
            if (setter == null)
            {
                return;
            }

            ClearHotkeyCapture();
            setter(vkCode);
            MarkDirty();
            BuildActiveTab();
            BuildTelemetry();
            UpdatePreviewAndStatus();
        }

        private void OnPreviewKeyDown(object sender, KeyEventArgs e)
        {
            if (_pendingHotkeySetter == null)
            {
                return;
            }

            var key = e.Key == Key.System ? e.SystemKey : e.Key;
            if (key == Key.ImeProcessed)
            {
                key = e.ImeProcessedKey;
            }

            if (key == Key.Escape)
            {
                ClearHotkeyCapture();
                BuildActiveTab();
                e.Handled = true;
                return;
            }

            var vkCode = KeyInterop.VirtualKeyFromKey(key);
            if (vkCode != 0)
            {
                CompleteHotkeyCapture(vkCode);
                e.Handled = true;
            }
        }

        private void OnPreviewMouseDown(object sender, MouseButtonEventArgs e)
        {
            if (_pendingHotkeySetter == null)
            {
                return;
            }

            if (IsInsideButton(e.OriginalSource as DependencyObject))
            {
                return;
            }

            var vkCode = VirtualKeyFromMouseButton(e.ChangedButton);
            if (vkCode != 0)
            {
                CompleteHotkeyCapture(vkCode);
                e.Handled = true;
            }
        }

        private static bool IsInsideButton(DependencyObject source)
        {
            while (source != null)
            {
                if (source is System.Windows.Controls.Button)
                {
                    return true;
                }

                try
                {
                    source = VisualTreeHelper.GetParent(source);
                }
                catch (InvalidOperationException)
                {
                    return false;
                }
            }

            return false;
        }

        private static int VirtualKeyFromMouseButton(MouseButton button)
        {
            switch (button)
            {
                case MouseButton.Left: return 0x01;
                case MouseButton.Right: return 0x02;
                case MouseButton.Middle: return 0x04;
                case MouseButton.XButton1: return 0x05;
                case MouseButton.XButton2: return 0x06;
                default: return 0;
            }
        }

        private UIElement Slider(string label, string description, double value, double min, double max, double step, string unit, Action<double> setter)
        {
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            var stack = new StackPanel();
            card.Child = stack;

            var header = new Grid();
            header.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            header.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            var name = LabelWithHelp(label, "#d4d4d8", description);
            header.Children.Add(name);
            var valueText = MonoBadge(FormatSliderValue(value, step, unit), "#3b0a45", "#f0abfc", "#a21caf");
            Grid.SetColumn(valueText, 1);
            header.Children.Add(valueText);
            stack.Children.Add(header);

            if (!string.IsNullOrEmpty(description))
            {
                stack.Children.Add(Description(description));
            }

            var trackCanvas = new Canvas
            {
                Height = 24,
                Margin = new Thickness(0, 14, 0, 0),
                Cursor = Cursors.Hand
            };
            var track = new Border
            {
                Height = 5,
                CornerRadius = new CornerRadius(3),
                Background = B("#27272a")
            };
            var fill = new Border
            {
                Height = 5,
                CornerRadius = new CornerRadius(3),
                Background = B("#d946ef")
            };
            var thumb = new Border
            {
                Width = 13,
                Height = 13,
                Background = B("#fdf4ff"),
                BorderBrush = B("#d946ef"),
                BorderThickness = new Thickness(1),
                RenderTransform = new RotateTransform(45),
                RenderTransformOrigin = new Point(0.5, 0.5)
            };
            trackCanvas.Children.Add(track);
            trackCanvas.Children.Add(fill);
            trackCanvas.Children.Add(thumb);

            var current = value;
            var dragging = false;
            Action updateSliderVisual = delegate
            {
                var width = Math.Max(1.0, trackCanvas.ActualWidth);
                var pct = (current - min) / Math.Max(0.000001, max - min);
                pct = Math.Max(0.0, Math.Min(1.0, pct));
                track.Width = width;
                fill.Width = width * pct;
                Canvas.SetLeft(track, 0);
                Canvas.SetTop(track, 10);
                Canvas.SetLeft(fill, 0);
                Canvas.SetTop(fill, 10);
                Canvas.SetLeft(thumb, Math.Max(0, width * pct - 6.5));
                Canvas.SetTop(thumb, 6);
            };
            Action<double> applySliderX = delegate(double x)
            {
                var width = Math.Max(1.0, trackCanvas.ActualWidth);
                var pct = Math.Max(0.0, Math.Min(1.0, x / width));
                var next = min + pct * (max - min);
                if (step > 0)
                {
                    next = min + Math.Round((next - min) / step) * step;
                }
                next = Math.Max(min, Math.Min(max, next));
                if (Math.Abs(next - current) < 0.000001)
                {
                    return;
                }
                current = next;
                setter(next);
                valueText.Text = FormatSliderValue(next, step, unit);
                MarkDirty();
                UpdatePreviewAndStatus();
                updateSliderVisual();
            };
            trackCanvas.SizeChanged += delegate { updateSliderVisual(); };
            trackCanvas.Loaded += delegate { updateSliderVisual(); };
            trackCanvas.MouseLeftButtonDown += delegate(object sender, MouseButtonEventArgs e)
            {
                dragging = true;
                trackCanvas.CaptureMouse();
                applySliderX(e.GetPosition(trackCanvas).X);
            };
            trackCanvas.MouseMove += delegate(object sender, MouseEventArgs e)
            {
                if (dragging)
                {
                    applySliderX(e.GetPosition(trackCanvas).X);
                }
            };
            trackCanvas.MouseLeftButtonUp += delegate
            {
                dragging = false;
                trackCanvas.ReleaseMouseCapture();
            };
            stack.Children.Add(trackCanvas);
            return card;
        }

        private UIElement TextField(string label, string description, string value, Action<string> setter)
        {
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            var stack = new StackPanel();
            card.Child = stack;
            stack.Children.Add(LabelWithHelp(label, "#d4d4d8", description));
            if (!string.IsNullOrEmpty(description))
            {
                stack.Children.Add(Description(description));
            }

            var textBox = new TextBox
            {
                Text = value ?? "",
                Background = B("#050508"),
                Foreground = B("#e5e7eb"),
                BorderBrush = B("#27272a"),
                BorderThickness = new Thickness(1),
                Padding = new Thickness(10, 7, 10, 7),
                Margin = new Thickness(0, 12, 0, 0),
                FontFamily = new FontFamily("Consolas"),
                FontSize = 12
            };
            textBox.TextChanged += delegate
            {
                setter(textBox.Text);
                MarkDirty();
                BuildTelemetry();
                UpdatePreviewAndStatus();
            };
            stack.Children.Add(textBox);
            return card;
        }

        private UIElement MakcuProtocolSelector()
        {
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            var stack = new StackPanel();
            card.Child = stack;
            stack.Children.Add(LabelWithHelp("协议", "#d4d4d8", "当前只支持 ASCII 协议；V2 入口保留但暂不可用"));
            stack.Children.Add(Description("当前运行端仅支持 ASCII；V2 为保留项，暂不可用"));

            var row = new WrapPanel { Margin = new Thickness(0, 12, 0, 0) };
            var asciiActive = _config.MakcuProtocol == 0;
            var ascii = Button("ASCII", asciiActive ? "#1e1b4b" : "#050508", asciiActive ? "#c4b5fd" : "#71717a", delegate
            {
                _config.MakcuProtocol = 0;
                MarkDirty();
                BuildActiveTab();
                BuildTelemetry();
                UpdatePreviewAndStatus();
            });
            ascii.Margin = new Thickness(0, 0, 8, 8);
            row.Children.Add(ascii);

            var v2 = Button("V2 保留", _config.MakcuProtocol == 1 ? "#3f0b17" : "#050508", _config.MakcuProtocol == 1 ? "#fb7185" : "#52525b", delegate { });
            v2.IsEnabled = false;
            v2.Opacity = _config.MakcuProtocol == 1 ? 0.75 : 0.45;
            v2.Margin = new Thickness(0, 0, 8, 8);
            row.Children.Add(v2);

            stack.Children.Add(row);
            return card;
        }

        private UIElement MakcuConnectionCard()
        {
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            var stack = new StackPanel();
            card.Child = stack;
            stack.Children.Add(LabelWithHelp("连接", "#d4d4d8", "保存当前串口配置，并让后台 C++ 核心立即连接或重连 MAKCU"));
            stack.Children.Add(Description("保存当前串口设置，并让运行核心立即连接或重连 MAKCU"));

            var button = Button("连接/重连 MAKCU", "#052e2b", "#34d399", ConnectMakcu);
            button.Margin = new Thickness(0, 12, 8, 0);
            stack.Children.Add(button);
            var testButton = Button("测试移动", "#1e1b4b", "#c4b5fd", TestMakcuBackendMove);
            testButton.Margin = new Thickness(0, 8, 8, 0);
            stack.Children.Add(testButton);
            return card;
        }

        private UIElement Combo(string label, string description, List<KeyValuePair<int, string>> items, int selectedValue, Action<int> setter)
        {
            var card = Card();
            card.Margin = new Thickness(0, 0, 12, 12);
            var stack = new StackPanel();
            card.Child = stack;
            stack.Children.Add(LabelWithHelp(label, "#d4d4d8", description));
            if (!string.IsNullOrEmpty(description))
            {
                stack.Children.Add(Description(description));
            }

            var row = new WrapPanel { Margin = new Thickness(0, 12, 0, 0) };
            foreach (var item in items)
            {
                var active = item.Key == selectedValue;
                var chip = Button(item.Value.ToUpperInvariant(), active ? "#1e1b4b" : "#050508", active ? "#c4b5fd" : "#71717a", delegate
                {
                    setter(item.Key);
                    MarkDirty();
                    BuildActiveTab();
                    BuildTelemetry();
                    UpdatePreviewAndStatus();
                });
                chip.Margin = new Thickness(0, 0, 8, 8);
                row.Children.Add(chip);
            }
            stack.Children.Add(row);
            return card;
        }

        private static List<KeyValuePair<int, string>> HotkeyItems()
        {
            return new List<KeyValuePair<int, string>>
            {
                new KeyValuePair<int, string>(0x06, "鼠标侧键5"),
                new KeyValuePair<int, string>(0x05, "鼠标侧键4"),
                new KeyValuePair<int, string>(0x02, "右键"),
                new KeyValuePair<int, string>(0x01, "左键")
            };
        }

        private static string HotkeyName(int vkCode)
        {
            if (vkCode == 0) return "禁用";
            if (vkCode >= 0x30 && vkCode <= 0x39) return ((char)vkCode).ToString();
            if (vkCode >= 0x41 && vkCode <= 0x5A) return ((char)vkCode).ToString();
            if (vkCode >= 0x70 && vkCode <= 0x87) return "F" + (vkCode - 0x6F).ToString();

            switch (vkCode)
            {
                case 0x01: return "左键";
                case 0x02: return "右键";
                case 0x04: return "鼠标中键";
                case 0x05: return "鼠标侧键4";
                case 0x06: return "鼠标侧键5";
                case 0x08: return "Backspace";
                case 0x09: return "Tab";
                case 0x0D: return "Enter";
                case 0x10: return "Shift";
                case 0x11: return "Ctrl";
                case 0x12: return "Alt";
                case 0x14: return "CapsLock";
                case 0x20: return "Space";
                case 0x25: return "Left";
                case 0x26: return "Up";
                case 0x27: return "Right";
                case 0x28: return "Down";
                default: return "VK 0x" + vkCode.ToString("X2");
            }
        }

        private static List<KeyValuePair<int, string>> TargetModeItems()
        {
            return new List<KeyValuePair<int, string>>
            {
                new KeyValuePair<int, string>(0, "离准星最近"),
                new KeyValuePair<int, string>(1, "置信度最高"),
                new KeyValuePair<int, string>(2, "框最大")
            };
        }

        private static List<KeyValuePair<int, string>> AimFilterModeItems()
        {
            return new List<KeyValuePair<int, string>>
            {
                new KeyValuePair<int, string>(0, "关闭"),
                new KeyValuePair<int, string>(1, "One Euro"),
                new KeyValuePair<int, string>(2, "Kalman")
            };
        }

        private static string AimFilterModeName(int mode)
        {
            switch (ConfigStore.NormalizeAimFilterMode(mode))
            {
                case 1: return "One Euro";
                case 2: return "Kalman";
                default: return "关闭";
            }
        }

        private static string AimFilterModeColor(int mode)
        {
            switch (ConfigStore.NormalizeAimFilterMode(mode))
            {
                case 1: return "#22d3ee";
                case 2: return "#fbbf24";
                default: return "#71717a";
            }
        }

        private static List<KeyValuePair<int, string>> ControlBackendItems()
        {
            return new List<KeyValuePair<int, string>>
            {
                new KeyValuePair<int, string>(0, "Win32"),
                new KeyValuePair<int, string>(1, "MAKCU")
            };
        }

        private static List<KeyValuePair<int, string>> MakcuBaudItems()
        {
            return new List<KeyValuePair<int, string>>
            {
                new KeyValuePair<int, string>(9600, "9600"),
                new KeyValuePair<int, string>(57600, "57600"),
                new KeyValuePair<int, string>(115200, "115200"),
                new KeyValuePair<int, string>(921600, "921600")
            };
        }

        private StackPanel ContentStack()
        {
            return new StackPanel { MaxWidth = 760 };
        }

        private Border Card()
        {
            return new Border
            {
                Background = B("#0b0b10"),
                BorderBrush = B("#27272a"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(16),
                Margin = new Thickness(0, 0, 0, 12)
            };
        }

        private TextBlock CardLabel(string text, string color)
        {
            return new TextBlock
            {
                Text = text,
                Foreground = B(color),
                FontSize = 13,
                FontWeight = FontWeights.Bold,
                TextWrapping = TextWrapping.Wrap
            };
        }

        private UIElement LabelWithHelp(string text, string color, string description)
        {
            var row = new Grid();
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

            var label = CardLabel(text, color);
            Grid.SetColumn(label, 0);
            row.Children.Add(label);

            var help = new Border
            {
                Width = 18,
                Height = 18,
                CornerRadius = new CornerRadius(9),
                Background = B("#18181b"),
                BorderBrush = B("#3f3f46"),
                BorderThickness = new Thickness(1),
                Margin = new Thickness(8, 0, 0, 0),
                Cursor = Cursors.Help,
                ToolTip = ParameterHelp.Build(text, description),
                VerticalAlignment = VerticalAlignment.Top
            };
            help.Child = new TextBlock
            {
                Text = "?",
                Foreground = B("#a1a1aa"),
                FontSize = 11,
                FontWeight = FontWeights.Bold,
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center,
                TextAlignment = TextAlignment.Center
            };
            Grid.SetColumn(help, 1);
            row.Children.Add(help);

            return row;
        }

        private TextBlock Description(string text)
        {
            return new TextBlock
            {
                Text = text,
                Foreground = B("#71717a"),
                FontSize = 11,
                Margin = new Thickness(0, 4, 0, 0),
                TextWrapping = TextWrapping.Wrap
            };
        }

        private TextBlock SectionTitle(string text, string color)
        {
            return new TextBlock
            {
                Text = text,
                Foreground = B(color),
                FontSize = 12,
                FontWeight = FontWeights.Bold,
                Margin = new Thickness(0, 0, 0, 12)
            };
        }

        private TextBlock CardTitle(string title, string subtitle)
        {
            var tb = new TextBlock
            {
                Text = string.IsNullOrEmpty(subtitle) ? title : title + "\n" + subtitle,
                Foreground = B("#e5e7eb"),
                FontSize = 13,
                FontWeight = FontWeights.Bold,
                TextWrapping = TextWrapping.Wrap
            };
            return tb;
        }

        private UIElement NavButton(string id, string label, string glyph)
        {
            var active = _activeTab == id;
            var button = new Button
            {
                Content = glyph + "   " + label,
                Background = active ? B("#082f49") : B("#050508"),
                Foreground = active ? B("#22d3ee") : B("#71717a"),
                BorderBrush = active ? B("#155e75") : B("#18181b"),
                BorderThickness = new Thickness(1),
                Padding = new Thickness(14, 10, 14, 10),
                Margin = new Thickness(0, 0, 0, 8),
                HorizontalContentAlignment = HorizontalAlignment.Left,
                FontWeight = FontWeights.Bold,
                Cursor = Cursors.Hand
            };
            ApplyButtonTemplate(button);
            button.Click += delegate
            {
                _activeTab = id;
                RefreshAll();
            };
            return button;
        }

        private UIElement SidebarGroupTitle(string label, string color)
        {
            var row = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 0, 0, 10) };
            row.Children.Add(new Border
            {
                Width = 7,
                Height = 7,
                CornerRadius = new CornerRadius(4),
                Background = B(color),
                Margin = new Thickness(0, 5, 8, 0)
            });
            row.Children.Add(new TextBlock
            {
                Text = label,
                Foreground = B(color),
                FontSize = 12,
                FontWeight = FontWeights.Bold
            });
            return row;
        }

        private UIElement StatusRow(string label, string value, string color)
        {
            var border = new Border
            {
                Background = B("#111116"),
                BorderBrush = B("#27272a"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(6),
                Padding = new Thickness(10, 7, 10, 7),
                Margin = new Thickness(0, 0, 0, 8)
            };
            var grid = new Grid();
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            border.Child = grid;

            grid.Children.Add(MonoText(label, "#71717a", 11));
            var val = MonoText(value, color, 11);
            val.FontWeight = FontWeights.Bold;
            Grid.SetColumn(val, 1);
            grid.Children.Add(val);
            return border;
        }

        private UIElement BuildStatusIndicatorBar()
        {
            var border = new Border
            {
                Background = B("#050508"),
                BorderBrush = B("#18181b"),
                BorderThickness = new Thickness(0, 1, 0, 0),
                Padding = new Thickness(18, 10, 18, 10)
            };

            var row = new WrapPanel
            {
                Orientation = Orientation.Horizontal,
                VerticalAlignment = VerticalAlignment.Center
            };
            border.Child = row;

            row.Children.Add(StatusIndicator("后台", out _indicatorRuntime));
            row.Children.Add(StatusIndicator("核心", out _indicatorCore));
            row.Children.Add(StatusIndicator("控制", out _indicatorControl));
            row.Children.Add(StatusIndicator("MAKCU", out _indicatorMakcu));
            row.Children.Add(StatusIndicator("模型", out _indicatorModel));
            row.Children.Add(StatusIndicator("Overlay", out _indicatorOverlay));
            row.Children.Add(StatusIndicator("配置", out _indicatorConfig));
            row.Children.Add(StatusIndicator("日志", out _indicatorLog));
            return border;
        }

        private UIElement StatusIndicator(string label, out TextBlock valueText)
        {
            var border = new Border
            {
                Background = B("#0b0b10"),
                BorderBrush = B("#27272a"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(6),
                Padding = new Thickness(10, 6, 10, 6),
                Margin = new Thickness(0, 0, 8, 0)
            };

            var stack = new StackPanel { Orientation = Orientation.Horizontal };
            border.Child = stack;
            stack.Children.Add(MonoText(label + " ", "#71717a", 11));
            valueText = MonoText("", "#d4d4d8", 11);
            valueText.FontWeight = FontWeights.Bold;
            stack.Children.Add(valueText);
            return border;
        }

        private UIElement LegendRow(string color, string label, string detail)
        {
            var row = new Grid { Margin = new Thickness(0, 0, 0, 9) };
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

            row.Children.Add(new Border
            {
                Width = 8,
                Height = 8,
                CornerRadius = new CornerRadius(2),
                Background = B(color),
                Margin = new Thickness(0, 4, 10, 0)
            });

            var left = MonoText(label, color, 11);
            Grid.SetColumn(left, 1);
            row.Children.Add(left);

            var right = MonoText(detail, "#71717a", 10);
            Grid.SetColumn(right, 2);
            row.Children.Add(right);
            return row;
        }

        private UIElement PathLine(string label, string path)
        {
            var text = MonoText(label + ": " + path, "#a1a1aa", 11);
            text.TextWrapping = TextWrapping.Wrap;
            text.Margin = new Thickness(0, 8, 0, 0);
            return text;
        }

        private Button Button(string text, string bg, string fg, Action click)
        {
            var button = new Button
            {
                Content = text,
                Background = B(bg),
                Foreground = B(fg),
                BorderBrush = B(fg),
                BorderThickness = new Thickness(1),
                Padding = new Thickness(14, 7, 14, 7),
                Margin = new Thickness(0, 0, 8, 0),
                FontSize = 12,
                FontWeight = FontWeights.Bold,
                Cursor = Cursors.Hand
            };
            ApplyButtonTemplate(button);
            button.Click += delegate
            {
                ClearHotkeyCapture();
                click();
            };
            return button;
        }

        private static void ApplyButtonTemplate(Button button)
        {
            button.VerticalContentAlignment = VerticalAlignment.Center;
            button.Template = (ControlTemplate)XamlReader.Parse(
                "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='{x:Type Button}'>" +
                "<Border x:Name='Bd' Background='{TemplateBinding Background}' BorderBrush='{TemplateBinding BorderBrush}' " +
                "BorderThickness='{TemplateBinding BorderThickness}' CornerRadius='7' RenderTransformOrigin='0.5,0.5'>" +
                "<ContentPresenter Margin='{TemplateBinding Padding}' HorizontalAlignment='{TemplateBinding HorizontalContentAlignment}' " +
                "VerticalAlignment='{TemplateBinding VerticalContentAlignment}' RecognizesAccessKey='True'/>" +
                "</Border>" +
                "<ControlTemplate.Triggers>" +
                "<Trigger Property='IsMouseOver' Value='True'><Setter TargetName='Bd' Property='Opacity' Value='0.86'/></Trigger>" +
                "<Trigger Property='IsPressed' Value='True'><Setter TargetName='Bd' Property='RenderTransform'><Setter.Value>" +
                "<ScaleTransform ScaleX='0.98' ScaleY='0.98'/></Setter.Value></Setter></Trigger>" +
                "</ControlTemplate.Triggers>" +
                "</ControlTemplate>");
        }

        private TextBlock Badge(string text, string bg, string fg, string border)
        {
            var badge = MonoBadge(text, bg, fg, border);
            badge.Margin = new Thickness(12, 2, 0, 0);
            return badge;
        }

        private TextBlock MonoBadge(string text, string bg, string fg, string border)
        {
            var tb = MonoText(text, fg, 11);
            tb.Background = B(bg);
            tb.Padding = new Thickness(8, 2, 8, 2);
            return tb;
        }

        private TextBlock MonoText(string text, string color, double size)
        {
            return new TextBlock
            {
                Text = text,
                Foreground = B(color),
                FontFamily = new FontFamily("Consolas"),
                FontSize = size
            };
        }

        private void UpdatePreviewAndStatus()
        {
            if (_hudPreview != null)
            {
                _hudPreview.Config = _config;
                _hudPreview.InvalidateVisual();
            }
            if (_runtimeStatus != null)
            {
                _runtimeStatus.Text = "进程：" + RuntimeProcessController.FormatStatus(_runtimeController.State);
                _runtimeStatus.Foreground = IsRuntimeRunning() ? B("#34d399") : B("#71717a");
            }
            if (_modelStatus != null)
            {
                _modelStatus.Text = "启动模型：" + CurrentModelName();
                _modelStatus.Foreground = B("#a78bfa");
            }
            if (_logStatus != null)
            {
                var logPaths = _runtimeController.LastLogPaths;
                _logStatus.Text = logPaths == null ? UiText.RuntimeNotStarted : UiText.RuntimeLogs + "：" + logPaths.RuntimeLogPath;
                _logStatus.Foreground = B(logPaths == null ? "#71717a" : "#a1a1aa");
            }
            UpdateBottomIndicators();
        }

        private void UpdateBottomIndicators()
        {
            var runtimeRunning = IsRuntimeRunning();
            SetIndicator(_indicatorRuntime, RuntimeProcessController.FormatStatus(_runtimeController.State), runtimeRunning ? "#34d399" : "#71717a");
            var core = RuntimeStatusInspector.DescribeRuntimeCore(_runtimeCore);
            SetIndicator(_indicatorCore, core.Text, core.Color);
            SetIndicator(_indicatorControl, ControlOutputSummary(), _config.ControlBackend == 1 ? "#22d3ee" : "#a1a1aa");

            var makcu = RuntimeStatusInspector.DescribeMakcu(_config, _runtimeController.State, CurrentRuntimeLogPath());
            SetIndicator(_indicatorMakcu, makcu.Text, makcu.Color);

            SetIndicator(_indicatorModel, CurrentModelName(), "#a78bfa");
            SetIndicator(_indicatorOverlay, _config.ShowOverlay ? "显示" : "隐藏", _config.ShowOverlay ? "#34d399" : "#71717a");
            SetIndicator(_indicatorConfig, _dirty ? UiText.Unsaved : "已保存", _dirty ? "#fbbf24" : "#34d399");
            SetIndicator(_indicatorLog, _runtimeController.LastLogPaths == null ? "未创建" : Path.GetFileName(_runtimeController.LastLogPaths.RuntimeLogPath), _runtimeController.LastLogPaths == null ? "#71717a" : "#a1a1aa");
        }

        private void SetIndicator(TextBlock textBlock, string text, string color)
        {
            if (textBlock == null)
            {
                return;
            }
            textBlock.Text = text;
            textBlock.Foreground = B(color);
        }

        private string CurrentRuntimeLogPath()
        {
            return _runtimeController.LastLogPaths == null ? "" : _runtimeController.LastLogPaths.RuntimeLogPath;
        }

        private bool IsSelectedModel(string path)
        {
            if (string.IsNullOrEmpty(path) || string.IsNullOrEmpty(_config.ModelPath))
            {
                return false;
            }
            return string.Equals(Path.GetFullPath(path), Path.GetFullPath(_config.ModelPath), StringComparison.OrdinalIgnoreCase);
        }

        private bool ContainsModel(string path)
        {
            foreach (var model in _models)
            {
                if (string.Equals(Path.GetFullPath(model.FullPath), Path.GetFullPath(path), StringComparison.OrdinalIgnoreCase))
                {
                    return true;
                }
            }
            return false;
        }

        private string CurrentModelName()
        {
            if (string.IsNullOrEmpty(_config.ModelPath))
            {
                return "默认 yolo11s.engine";
            }
            return Path.GetFileName(_config.ModelPath);
        }

        private string ControlOutputSummary()
        {
            if (_config.ControlBackend != 1)
            {
                return "Win32";
            }

            var port = string.IsNullOrWhiteSpace(_config.MakcuPort) ? "未配置串口" : _config.MakcuPort.Trim();
            var protocol = "ASCII";
            return "MAKCU " + port + " " + _config.MakcuBaud + " " + protocol;
        }

        private static string ShortenPath(string path)
        {
            if (string.IsNullOrEmpty(path))
            {
                return "未显式选择模型";
            }
            return path;
        }

        private static string FormatSliderValue(double value, double step, string unit)
        {
            string format = step < 0.01 ? "0.000" : step < 0.1 ? "0.00" : step < 1 ? "0.0" : "0";
            return value.ToString(format) + unit;
        }

        private bool IsRuntimeRunning()
        {
            return _runtimeController.IsRuntimeRunning();
        }

        private static string Quote(string value)
        {
            return "\"" + value.Replace("\"", "\\\"") + "\"";
        }

        private static SolidColorBrush B(string hex)
        {
            return new SolidColorBrush((Color)ColorConverter.ConvertFromString(hex));
        }
    }

    public sealed class HudPreview : FrameworkElement
    {
        public AimbotConfig Config { get; set; }

        protected override void OnRender(DrawingContext dc)
        {
            base.OnRender(dc);
            var w = ActualWidth;
            var h = ActualHeight;
            var rect = new Rect(0, 0, w, h);
            dc.DrawRoundedRectangle(new SolidColorBrush((Color)ColorConverter.ConvertFromString("#050508")), new Pen(Brush("#27272a"), 1), rect, 8, 8);

            for (int i = 1; i < 10; i++)
            {
                var x = w * i / 10.0;
                var y = h * i / 10.0;
                dc.DrawLine(new Pen(Brush("#1f2937"), 0.5), new Point(x, 0), new Point(x, h));
                dc.DrawLine(new Pen(Brush("#1f2937"), 0.5), new Point(0, y), new Point(w, y));
            }

            var cfg = Config ?? AimbotConfig.CreateDefault();
            var cx = w / 2.0;
            var cy = h / 2.0;

            if (cfg.ShowFov)
            {
                dc.DrawLine(new Pen(Brush("#22d3ee"), 1.5), new Point(cx - 11, cy), new Point(cx + 11, cy));
                dc.DrawLine(new Pen(Brush("#22d3ee"), 1.5), new Point(cx, cy - 11), new Point(cx, cy + 11));
            }

            if (cfg.ShowDetectionRange)
            {
                var size = Math.Min(Math.Max(cfg.DetectionRangePx * 0.22, 42), Math.Min(w, h) - 24);
                var r = new Rect(cx - size / 2, cy - size / 2, size, size);
                dc.DrawRectangle(null, new Pen(Brush("#155e75"), 1), r);
                DrawCorners(dc, r, Brush("#22d3ee"));
            }

            var box = new Rect(w * 0.60, h * 0.28, 54, 90);
            var aim = new Point(box.Left + box.Width / 2.0, box.Top + box.Height * cfg.AimOffsetY);

            if (cfg.ShowLine && cfg.ShowBox)
            {
                dc.DrawLine(new Pen(Brush("#34d399"), 1), new Point(cx, cy), aim);
            }

            if (cfg.ShowBox)
            {
                dc.DrawRectangle(new SolidColorBrush(Color.FromArgb(18, 52, 211, 153)), new Pen(Brush("#34d399"), 1.5), box);
                DrawCorners(dc, box, Brush("#34d399"));
                if (cfg.ShowTrackingInfo)
                {
                    var text = new FormattedText("ID:01 [0.89] TRK", System.Globalization.CultureInfo.InvariantCulture, FlowDirection.LeftToRight, new Typeface("Consolas"), 10, Brush("#a7f3d0"), 1.0);
                    dc.DrawText(text, new Point(box.Left, Math.Max(4, box.Top - 18)));
                }
                dc.DrawEllipse(Brush("#fb7185"), null, aim, 4, 4);
            }
        }

        private static void DrawCorners(DrawingContext dc, Rect r, Brush brush)
        {
            var pen = new Pen(brush, 2);
            var s = 10.0;
            dc.DrawLine(pen, r.TopLeft, new Point(r.Left + s, r.Top));
            dc.DrawLine(pen, r.TopLeft, new Point(r.Left, r.Top + s));
            dc.DrawLine(pen, r.TopRight, new Point(r.Right - s, r.Top));
            dc.DrawLine(pen, r.TopRight, new Point(r.Right, r.Top + s));
            dc.DrawLine(pen, r.BottomLeft, new Point(r.Left + s, r.Bottom));
            dc.DrawLine(pen, r.BottomLeft, new Point(r.Left, r.Bottom - s));
            dc.DrawLine(pen, r.BottomRight, new Point(r.Right - s, r.Bottom));
            dc.DrawLine(pen, r.BottomRight, new Point(r.Right, r.Bottom - s));
        }

        private static Brush Brush(string hex)
        {
            return new SolidColorBrush((Color)ColorConverter.ConvertFromString(hex));
        }
    }
}
