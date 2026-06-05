using System;
using System.IO;
using System.Text;

namespace AimbotControlPanel
{
    public sealed class StatusValue
    {
        public string Text { get; private set; }
        public string Color { get; private set; }

        public StatusValue(string text, string color)
        {
            Text = text;
            Color = color;
        }
    }

    public static class RuntimeStatusInspector
    {
        public static StatusValue DescribeRuntimeCore(RuntimeExecutableInfo runtime)
        {
            if (runtime == null)
            {
                return new StatusValue("未解析", "#71717a");
            }

            if (string.Equals(runtime.Source, RuntimeExecutableInfo.EmbeddedSource, StringComparison.OrdinalIgnoreCase))
            {
                return new StatusValue("内置 " + runtime.ShortHash, "#22d3ee");
            }

            if (string.Equals(runtime.Source, RuntimeExecutableInfo.ExternalSource, StringComparison.OrdinalIgnoreCase))
            {
                return new StatusValue("外部 " + runtime.ShortHash, "#fbbf24");
            }

            return new StatusValue(runtime.ShortHash, "#a1a1aa");
        }

        public static StatusValue DescribeMakcu(AimbotConfig config, RuntimeState runtimeState, string runtimeLogPath)
        {
            if (config.ControlBackend != 1)
            {
                return new StatusValue("未启用", "#71717a");
            }

            if (string.IsNullOrWhiteSpace(config.MakcuPort))
            {
                return new StatusValue("未配置串口", "#fb7185");
            }

            var prefix = config.MakcuPort.Trim() + " ";
            if (runtimeState != RuntimeState.Running && runtimeState != RuntimeState.Starting)
            {
                return new StatusValue(prefix + "后台未运行", "#71717a");
            }

            var log = ReadLogTail(runtimeLogPath);
            if (log.IndexOf("MAKCU fallback to Win32", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                return new StatusValue(prefix + "回退 Win32", "#fbbf24");
            }
            if (log.IndexOf("MAKCU dropped move", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                return new StatusValue(prefix + "已丢弃输出", "#fb7185");
            }
            if (log.IndexOf("MAKCU write failed", StringComparison.OrdinalIgnoreCase) >= 0 ||
                log.IndexOf("MAKCU open failed", StringComparison.OrdinalIgnoreCase) >= 0 ||
                log.IndexOf("MAKCU serial port is not configured", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                return new StatusValue(prefix + "连接失败", "#fb7185");
            }
            if (log.IndexOf("MAKCU serial opened", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                return new StatusValue(prefix + "已连接", "#34d399");
            }

            return new StatusValue(prefix + "等待连接", "#fbbf24");
        }

        private static string ReadLogTail(string runtimeLogPath)
        {
            if (string.IsNullOrEmpty(runtimeLogPath) || !File.Exists(runtimeLogPath))
            {
                return "";
            }

            try
            {
                using (var stream = new FileStream(runtimeLogPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    var length = stream.Length;
                    var bytesToRead = (int)Math.Min(length, 32768);
                    stream.Seek(-bytesToRead, SeekOrigin.End);
                    var buffer = new byte[bytesToRead];
                    var read = stream.Read(buffer, 0, bytesToRead);
                    return Encoding.UTF8.GetString(buffer, 0, read);
                }
            }
            catch
            {
                return "";
            }
        }
    }
}
