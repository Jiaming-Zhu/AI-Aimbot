using System;
using System.IO;
using System.Reflection;

namespace AimbotControlPanel
{
    public static class EmbeddedRuntime
    {
        private const string ResourceName = "AimbotControlPanel.Resources.AI_Aimbot_CPP.exe";

        public static string ResolveRuntimeExecutable(AppPaths paths)
        {
            var extracted = ExtractBundledRuntime(paths.RuntimeCacheDir);
            if (!string.IsNullOrEmpty(extracted))
            {
                return extracted;
            }

            return paths.RuntimeExePath;
        }

        private static string ExtractBundledRuntime(string cacheDir)
        {
            var assembly = Assembly.GetExecutingAssembly();
            using (var stream = assembly.GetManifestResourceStream(ResourceName))
            {
                if (stream == null)
                {
                    return "";
                }

                Directory.CreateDirectory(cacheDir);
                var outputPath = Path.Combine(cacheDir, "AI_Aimbot_CPP_" + RuntimeBuildStamp(assembly) + ".exe");
                if (File.Exists(outputPath) && new FileInfo(outputPath).Length == stream.Length)
                {
                    return outputPath;
                }

                using (var output = new FileStream(outputPath, FileMode.Create, FileAccess.Write, FileShare.Read))
                {
                    stream.CopyTo(output);
                }
                CleanupOldRuntimeFiles(cacheDir, outputPath);
                return outputPath;
            }
        }

        private static string RuntimeBuildStamp(Assembly assembly)
        {
            try
            {
                return File.GetLastWriteTimeUtc(assembly.Location).Ticks.ToString();
            }
            catch
            {
                return DateTime.UtcNow.Ticks.ToString();
            }
        }

        private static void CleanupOldRuntimeFiles(string cacheDir, string keepPath)
        {
            try
            {
                foreach (var path in Directory.GetFiles(cacheDir, "AI_Aimbot_CPP_*.exe"))
                {
                    if (!string.Equals(path, keepPath, StringComparison.OrdinalIgnoreCase))
                    {
                        try
                        {
                            File.Delete(path);
                        }
                        catch
                        {
                        }
                    }
                }
            }
            catch
            {
            }
        }
    }
}
