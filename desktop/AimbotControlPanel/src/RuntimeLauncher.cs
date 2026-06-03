using System;
using System.Diagnostics;
using System.IO;

namespace AimbotControlPanel
{
    public static class RuntimeLauncher
    {
        public static ProcessStartInfo CreateStartInfo(string runBatPath, string modelPath)
        {
            RequirePath(runBatPath, "runBatPath");
            RequirePath(modelPath, "modelPath");

            var workingDirectory = Path.GetDirectoryName(runBatPath);
            var logDir = Path.Combine(workingDirectory, "logs");
            var stdoutLogPath = Path.Combine(logDir, "runtime_stdout_latest.log");
            var stderrLogPath = Path.Combine(logDir, "runtime_stderr_latest.log");

            Directory.CreateDirectory(logDir);

            var command =
                CmdArg(runBatPath)
                + " " + CmdArg(modelPath)
                + " > " + CmdArg(stdoutLogPath)
                + " 2> " + CmdArg(stderrLogPath);

            return BuildProcessStartInfo(workingDirectory, command);
        }

        public static ProcessStartInfo CreateStartInfo(
            string runBatPath,
            string modelPath,
            string configPath,
            string logDir,
            string runtimeLogPath,
            string stdoutLogPath,
            string stderrLogPath)
        {
            RequirePath(runBatPath, "runBatPath");
            RequirePath(modelPath, "modelPath");
            RequirePath(configPath, "configPath");
            RequirePath(logDir, "logDir");
            RequirePath(runtimeLogPath, "runtimeLogPath");
            RequirePath(stdoutLogPath, "stdoutLogPath");
            RequirePath(stderrLogPath, "stderrLogPath");

            Directory.CreateDirectory(logDir);

            var command =
                CmdArg(runBatPath)
                + Arg("--model", modelPath)
                + Arg("--config", configPath)
                + Arg("--log-dir", logDir)
                + Arg("--log-file", runtimeLogPath)
                + " > " + CmdArg(stdoutLogPath)
                + " 2> " + CmdArg(stderrLogPath);

            return BuildProcessStartInfo(Path.GetDirectoryName(runBatPath), command);
        }

        public static ProcessStartInfo CreateDirectStartInfo(
            string runtimeExePath,
            string modelPath,
            string configPath,
            string logDir,
            string runtimeLogPath,
            string stdoutLogPath,
            string stderrLogPath,
            string repoRoot)
        {
            RequirePath(runtimeExePath, "runtimeExePath");
            RequirePath(modelPath, "modelPath");
            RequirePath(configPath, "configPath");
            RequirePath(logDir, "logDir");
            RequirePath(runtimeLogPath, "runtimeLogPath");
            RequirePath(stdoutLogPath, "stdoutLogPath");
            RequirePath(stderrLogPath, "stderrLogPath");

            Directory.CreateDirectory(logDir);
            var workingDirectory = Path.GetDirectoryName(runtimeExePath);
            var startInfo = new ProcessStartInfo
            {
                FileName = runtimeExePath,
                Arguments =
                    Arg("--model", modelPath).TrimStart()
                    + Arg("--config", configPath)
                    + Arg("--log-dir", logDir)
                    + Arg("--log-file", runtimeLogPath),
                WorkingDirectory = workingDirectory,
                UseShellExecute = false,
                CreateNoWindow = true,
                WindowStyle = ProcessWindowStyle.Hidden,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };

            PrepareInheritedRuntimePath(repoRoot);

            return startInfo;
        }

        private static ProcessStartInfo BuildProcessStartInfo(string workingDirectory, string command)
        {
            return new ProcessStartInfo
            {
                FileName = "cmd.exe",
                Arguments = "/d /s /c " + CmdCommand(command),
                WorkingDirectory = workingDirectory,
                UseShellExecute = false,
                CreateNoWindow = true,
                WindowStyle = ProcessWindowStyle.Hidden
            };
        }

        private static void RequirePath(string value, string parameterName)
        {
            if (string.IsNullOrEmpty(value))
            {
                throw new ArgumentException("Path is required.", parameterName);
            }
        }

        private static string Arg(string name, string value)
        {
            return string.IsNullOrEmpty(value) ? "" : " " + name + " " + CmdArg(value);
        }

        private static string BuildRuntimePath(string repoRoot, string existingPath)
        {
            var path = "";
            AppendPath(ref path, @"D:\opencv\build\x64\vc16\bin");
            AppendPath(ref path, @"D:\TensorRT-10.14.1.48.Windows.win10.cuda-13.0\TensorRT-10.14.1.48\bin");
            if (!string.IsNullOrEmpty(repoRoot))
            {
                AppendPath(ref path, Path.Combine(repoRoot, ".tools", "cuda-13.0", "toolkit", "bin", "x64"));
            }
            AppendPath(ref path, existingPath);
            return path;
        }

        private static void AppendPath(ref string path, string value)
        {
            if (string.IsNullOrEmpty(value))
            {
                return;
            }
            path = string.IsNullOrEmpty(path) ? value : path + ";" + value;
        }

        private static void PrepareInheritedRuntimePath(string repoRoot)
        {
            var runtimePath = BuildRuntimePath(repoRoot, Environment.GetEnvironmentVariable("Path"));
            if (!string.IsNullOrEmpty(runtimePath))
            {
                Environment.SetEnvironmentVariable("Path", runtimePath);
            }
        }

        private static string CmdCommand(string command)
        {
            return "\"" + command + "\"";
        }

        private static string CmdArg(string value)
        {
            if (value.IndexOf('"') >= 0)
            {
                throw new ArgumentException("Command arguments may not contain quotes.", "value");
            }
            return "\"" + value + "\"";
        }
    }
}
