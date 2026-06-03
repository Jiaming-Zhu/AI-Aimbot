using System;
using System.Globalization;
using System.IO;

namespace AimbotControlPanel
{
    public sealed class RuntimeLogPaths
    {
        public string DirectoryPath { get; private set; }
        public string StdoutLatestPath { get; private set; }
        public string StderrLatestPath { get; private set; }
        public string RuntimeLogPath { get; private set; }

        public static RuntimeLogPaths Create(string directoryPath, DateTime now)
        {
            var stamp = now.ToString("yyyyMMdd_HHmmss", CultureInfo.InvariantCulture);
            var launchId = Guid.NewGuid().ToString("N").Substring(0, 8);
            return new RuntimeLogPaths
            {
                DirectoryPath = directoryPath,
                StdoutLatestPath = Path.Combine(directoryPath, "runtime_stdout_latest.log"),
                StderrLatestPath = Path.Combine(directoryPath, "runtime_stderr_latest.log"),
                RuntimeLogPath = Path.Combine(directoryPath, "runtime_" + stamp + "_" + launchId + ".log")
            };
        }
    }
}
