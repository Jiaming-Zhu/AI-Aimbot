using System;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;

namespace AimbotControlPanel
{
    public sealed class RuntimeExecutableInfo
    {
        public const string EmbeddedSource = "embedded";
        public const string ExternalSource = "external";

        public string ExecutablePath { get; private set; }
        public string Source { get; private set; }
        public string Sha256Hash { get; private set; }

        public RuntimeExecutableInfo(string executablePath, string source, string sha256Hash)
        {
            ExecutablePath = executablePath ?? "";
            Source = source ?? "";
            Sha256Hash = (sha256Hash ?? "").ToUpperInvariant();
        }

        public string ShortHash
        {
            get
            {
                if (string.IsNullOrEmpty(Sha256Hash))
                {
                    return "UNKNOWN";
                }
                return Sha256Hash.Length <= 8 ? Sha256Hash : Sha256Hash.Substring(0, 8);
            }
        }
    }

    public static class EmbeddedRuntime
    {
        private const string ResourceName = "AimbotControlPanel.Resources.AI_Aimbot_CPP.exe";

        public static string ResolveRuntimeExecutable(AppPaths paths)
        {
            return ResolveRuntime(paths).ExecutablePath;
        }

        public static RuntimeExecutableInfo ResolveRuntime(AppPaths paths)
        {
            var extracted = ExtractBundledRuntime(paths.RuntimeCacheDir);
            if (extracted != null)
            {
                return extracted;
            }

            return new RuntimeExecutableInfo(
                paths.RuntimeExePath,
                RuntimeExecutableInfo.ExternalSource,
                ComputeFileSha256(paths.RuntimeExePath));
        }

        public static string CacheFileNameForHash(string sha256Hash)
        {
            var hash = (sha256Hash ?? "").ToUpperInvariant();
            var shortHash = hash.Length <= 8 ? hash : hash.Substring(0, 8);
            if (string.IsNullOrEmpty(shortHash))
            {
                shortHash = "UNKNOWN";
            }
            return "AI_Aimbot_CPP_" + shortHash + ".exe";
        }

        private static RuntimeExecutableInfo ExtractBundledRuntime(string cacheDir)
        {
            var assembly = Assembly.GetExecutingAssembly();
            using (var stream = assembly.GetManifestResourceStream(ResourceName))
            {
                if (stream == null)
                {
                    return null;
                }

                var hash = ComputeStreamSha256(stream);
                Directory.CreateDirectory(cacheDir);
                var outputPath = Path.Combine(cacheDir, CacheFileNameForHash(hash));
                if (File.Exists(outputPath) && new FileInfo(outputPath).Length == stream.Length)
                {
                    return new RuntimeExecutableInfo(outputPath, RuntimeExecutableInfo.EmbeddedSource, hash);
                }

                stream.Position = 0;
                using (var output = new FileStream(outputPath, FileMode.Create, FileAccess.Write, FileShare.Read))
                {
                    stream.CopyTo(output);
                }
                CleanupOldRuntimeFiles(cacheDir, outputPath);
                return new RuntimeExecutableInfo(outputPath, RuntimeExecutableInfo.EmbeddedSource, hash);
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

        private static string ComputeFileSha256(string path)
        {
            if (string.IsNullOrEmpty(path) || !File.Exists(path))
            {
                return "";
            }

            try
            {
                using (var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    return ComputeStreamSha256(stream);
                }
            }
            catch
            {
                return "";
            }
        }

        private static string ComputeStreamSha256(Stream stream)
        {
            if (stream.CanSeek)
            {
                stream.Position = 0;
            }

            using (var sha = SHA256.Create())
            {
                var hashBytes = sha.ComputeHash(stream);
                if (stream.CanSeek)
                {
                    stream.Position = 0;
                }
                return BitConverter.ToString(hashBytes).Replace("-", "").ToUpperInvariant();
            }
        }
    }
}
