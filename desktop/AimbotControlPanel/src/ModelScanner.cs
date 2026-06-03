using System;
using System.Collections.Generic;
using System.IO;

namespace AimbotControlPanel
{
    public sealed class ModelInfo
    {
        public string FullPath { get; private set; }
        public string FileName { get; private set; }
        public string Extension { get; private set; }
        public string SourceFolder { get; private set; }
        public long LengthBytes { get; private set; }
        public DateTime LastWriteTime { get; private set; }

        public ModelInfo(string fullPath, string sourceFolder)
        {
            var file = new FileInfo(fullPath);
            FullPath = file.FullName;
            FileName = file.Name;
            Extension = file.Extension.ToLowerInvariant();
            SourceFolder = sourceFolder;
            LengthBytes = file.Exists ? file.Length : 0;
            LastWriteTime = file.Exists ? file.LastWriteTime : DateTime.MinValue;
        }

        public string DisplayName
        {
            get { return FileName + "  " + FormatSize(LengthBytes); }
        }

        public static string FormatSize(long bytes)
        {
            if (bytes >= 1024L * 1024L * 1024L)
            {
                return (bytes / (1024.0 * 1024.0 * 1024.0)).ToString("0.00") + " GiB";
            }
            if (bytes >= 1024L * 1024L)
            {
                return (bytes / (1024.0 * 1024.0)).ToString("0.0") + " MiB";
            }
            if (bytes >= 1024L)
            {
                return (bytes / 1024.0).ToString("0.0") + " KiB";
            }
            return bytes + " B";
        }
    }

    public static class ModelScanner
    {
        public static string ResolveDefaultModel(string repoRoot, string configuredPath)
        {
            if (!string.IsNullOrEmpty(configuredPath) && File.Exists(configuredPath))
            {
                return configuredPath;
            }

            var preferred = Path.Combine(repoRoot, "models", "hpre_yolo11s_640_stage2_fp16.engine");
            if (File.Exists(preferred))
            {
                return preferred;
            }

            var fallback = Path.Combine(repoRoot, "models", "yolo11s.engine");
            if (File.Exists(fallback))
            {
                return fallback;
            }

            var models = Scan(repoRoot);
            return models.Count > 0 ? models[0].FullPath : "";
        }

        public static List<ModelInfo> Scan(string repoRoot)
        {
            var models = new List<ModelInfo>();
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var folders = new[]
            {
                Path.Combine(repoRoot, "models"),
                Path.Combine(repoRoot, "cVersion", "build_codex", "models"),
                Path.Combine(repoRoot, "cVersion", "build", "models")
            };

            foreach (var folder in folders)
            {
                if (!Directory.Exists(folder))
                {
                    continue;
                }

                foreach (var path in Directory.GetFiles(folder, "*.engine", SearchOption.TopDirectoryOnly))
                {
                    var full = Path.GetFullPath(path);
                    if (seen.Add(full))
                    {
                        models.Add(new ModelInfo(full, folder));
                    }
                }
            }

            models.Sort(delegate(ModelInfo a, ModelInfo b)
            {
                var byName = string.Compare(a.FileName, b.FileName, StringComparison.OrdinalIgnoreCase);
                if (byName != 0)
                {
                    return byName;
                }
                return string.Compare(a.FullPath, b.FullPath, StringComparison.OrdinalIgnoreCase);
            });

            return models;
        }
    }
}
