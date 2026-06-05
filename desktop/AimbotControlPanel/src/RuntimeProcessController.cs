using System;
using System.Diagnostics;
using System.IO;

namespace AimbotControlPanel
{
    public enum RuntimeState
    {
        Stopped,
        Starting,
        Running,
        Exited
    }

    public sealed class RuntimeProcessController
    {
        private const string RuntimeProcessNamePrefix = "AI_Aimbot_CPP";

        private Process _launcherProcess;
        private Process _runtimeProcess;
        private DateTime _lastStartUtc;
        private StreamWriter _stdoutWriter;
        private StreamWriter _stderrWriter;
        private readonly object _writerLock = new object();

        public RuntimeLogPaths LastLogPaths { get; private set; }
        public RuntimeState State { get; private set; }

        public Process Start(ProcessStartInfo startInfo, RuntimeLogPaths logPaths)
        {
            StopOwnedRuntime();
            LastLogPaths = logPaths;
            _lastStartUtc = DateTime.UtcNow;
            State = RuntimeState.Starting;
            PrepareOutputWriters(startInfo, logPaths);
            var process = Process.Start(startInfo);
            _runtimeProcess = process;
            _launcherProcess = process;

            if (process != null && startInfo.RedirectStandardOutput)
            {
                process.OutputDataReceived += delegate(object sender, DataReceivedEventArgs args)
                {
                    WriteOutputLine(_stdoutWriter, args.Data);
                };
                process.BeginOutputReadLine();
            }
            if (process != null && startInfo.RedirectStandardError)
            {
                process.ErrorDataReceived += delegate(object sender, DataReceivedEventArgs args)
                {
                    WriteOutputLine(_stderrWriter, args.Data);
                };
                process.BeginErrorReadLine();
            }

            return process;
        }

        public bool IsRuntimeRunning()
        {
            if (_runtimeProcess != null)
            {
                try
                {
                    if (!_runtimeProcess.HasExited)
                    {
                        return true;
                    }
                }
                catch
            {
                }
            }
            return RuntimeProcessCount() > 0;
        }

        public int RuntimeProcessCount()
        {
            var count = 0;
            foreach (var process in Process.GetProcesses())
            {
                try
                {
                    if (IsRuntimeProcessName(process.ProcessName))
                    {
                        count++;
                    }
                }
                catch
                {
                }
                finally
                {
                    process.Dispose();
                }
            }
            return count;
        }

        public void Refresh()
        {
            if (IsRuntimeRunning())
            {
                State = RuntimeState.Running;
                return;
            }

            if (State == RuntimeState.Running)
            {
                State = RuntimeState.Exited;
                return;
            }

            if (State == RuntimeState.Starting &&
                (_runtimeProcess == null || _runtimeProcess.HasExited || (DateTime.UtcNow - _lastStartUtc).TotalSeconds > 8))
            {
                State = RuntimeState.Exited;
            }
        }

        public void MarkStopped()
        {
            State = RuntimeState.Stopped;
        }

        public void StopOwnedRuntime()
        {
            StopProcess(_runtimeProcess);
            if (_launcherProcess != _runtimeProcess)
            {
                StopProcess(_launcherProcess);
            }
            _runtimeProcess = null;
            _launcherProcess = null;
            CloseOutputWriters();
            State = RuntimeState.Stopped;
        }

        public int StopAllRuntimeProcesses()
        {
            var stopped = 0;
            foreach (var process in Process.GetProcesses())
            {
                var stoppedProcess = false;
                try
                {
                    if (IsRuntimeProcessName(process.ProcessName) && StopProcess(process))
                    {
                        stoppedProcess = true;
                        stopped++;
                    }
                }
                catch
                {
                }
                finally
                {
                    if (!stoppedProcess)
                    {
                        process.Dispose();
                    }
                }
            }
            State = RuntimeState.Stopped;
            return stopped;
        }

        public int StopForApplicationExit()
        {
            StopOwnedRuntime();
            return StopAllRuntimeProcesses();
        }

        public static string FormatStatus(RuntimeState state)
        {
            if (state == RuntimeState.Running) return UiText.RuntimeRunning;
            if (state == RuntimeState.Starting) return UiText.RuntimeStarting;
            if (state == RuntimeState.Exited) return UiText.RuntimeExited;
            return UiText.RuntimeStopped;
        }

        internal static bool IsRuntimeProcessName(string processName)
        {
            return processName != null &&
                processName.StartsWith(RuntimeProcessNamePrefix, StringComparison.OrdinalIgnoreCase);
        }

        private void PrepareOutputWriters(ProcessStartInfo startInfo, RuntimeLogPaths logPaths)
        {
            CloseOutputWriters();
            if (logPaths == null)
            {
                return;
            }

            Directory.CreateDirectory(logPaths.DirectoryPath);
            if (startInfo.RedirectStandardOutput)
            {
                _stdoutWriter = new StreamWriter(logPaths.StdoutLatestPath, false);
                _stdoutWriter.AutoFlush = true;
            }
            if (startInfo.RedirectStandardError)
            {
                _stderrWriter = new StreamWriter(logPaths.StderrLatestPath, false);
                _stderrWriter.AutoFlush = true;
            }
        }

        private void WriteOutputLine(StreamWriter writer, string line)
        {
            if (line == null || writer == null)
            {
                return;
            }
            lock (_writerLock)
            {
                try
                {
                    writer.WriteLine(line);
                }
                catch
                {
                }
            }
        }

        private void CloseOutputWriters()
        {
            lock (_writerLock)
            {
                CloseWriter(_stdoutWriter);
                CloseWriter(_stderrWriter);
                _stdoutWriter = null;
                _stderrWriter = null;
            }
        }

        private static void CloseWriter(StreamWriter writer)
        {
            if (writer == null)
            {
                return;
            }
            try
            {
                writer.Dispose();
            }
            catch
            {
            }
        }

        private static bool StopProcess(Process process)
        {
            if (process == null)
            {
                return false;
            }
            try
            {
                if (!process.HasExited)
                {
                    process.Kill();
                    process.WaitForExit(1500);
                    return true;
                }
            }
            catch
            {
            }
            finally
            {
                try
                {
                    process.Dispose();
                }
                catch
                {
                }
            }
            return false;
        }
    }
}
