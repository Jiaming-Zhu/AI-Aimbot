using System;
using System.IO;
using System.Reflection;

namespace AimbotControlPanel
{
    public sealed class AppPaths
    {
        public string RepoRoot { get; private set; }
        public string RuntimeExePath { get; private set; }
        public string RuntimeRunBatPath { get; private set; }
        public string RuntimeConfigPath { get; private set; }
        public string PanelLogDir { get; private set; }
        public string RuntimeCacheDir { get; private set; }

        public static AppPaths Resolve()
        {
            var root = FindRepoRoot(ApplicationBaseDirectory());
            var exe = Path.Combine(root, "cVersion", "build_codex", "AI_Aimbot_CPP.exe");
            if (!File.Exists(exe))
            {
                exe = Path.Combine(root, "cVersion", "build", "AI_Aimbot_CPP.exe");
            }

            var exeDir = Path.GetDirectoryName(exe) ?? Path.Combine(root, "cVersion", "build_codex");
            var runtimeCacheDir = Path.Combine(root, "desktop", "AimbotControlPanel", "runtime-cache");
            return new AppPaths
            {
                RepoRoot = root,
                RuntimeExePath = exe,
                RuntimeRunBatPath = Path.Combine(root, "cVersion", "run.bat"),
                RuntimeConfigPath = Path.Combine(exeDir, "aimbot_config.ini"),
                PanelLogDir = Path.Combine(root, "desktop", "AimbotControlPanel", "logs"),
                RuntimeCacheDir = runtimeCacheDir
            };
        }

        public static string FindRepoRoot(string startDirectory)
        {
            var dir = new DirectoryInfo(Path.GetFullPath(startDirectory));
            while (dir != null)
            {
                var runBat = Path.Combine(dir.FullName, "cVersion", "run.bat");
                var models = Path.Combine(dir.FullName, "models");
                if (File.Exists(runBat) && Directory.Exists(models))
                {
                    return dir.FullName;
                }
                dir = dir.Parent;
            }

            return Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "..", ".."));
        }

        private static string ApplicationBaseDirectory()
        {
            try
            {
                var location = Assembly.GetExecutingAssembly().Location;
                if (!string.IsNullOrEmpty(location))
                {
                    return Path.GetDirectoryName(location);
                }
            }
            catch
            {
            }
            return AppDomain.CurrentDomain.BaseDirectory;
        }
    }
}
