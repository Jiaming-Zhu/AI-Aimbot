using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;

namespace AimbotControlPanel
{
    public sealed class IniDocument
    {
        private readonly Dictionary<string, Dictionary<string, string>> _sections =
            new Dictionary<string, Dictionary<string, string>>(StringComparer.OrdinalIgnoreCase);

        private readonly List<string> _sectionOrder = new List<string>();

        public static IniDocument Load(string path)
        {
            var doc = new IniDocument();
            var section = "";
            foreach (var raw in File.ReadAllLines(path))
            {
                var line = raw.Trim();
                if (line.Length == 0 || line.StartsWith("#") || line.StartsWith(";"))
                {
                    continue;
                }
                if (line.StartsWith("[") && line.EndsWith("]"))
                {
                    section = line.Substring(1, line.Length - 2).Trim();
                    doc.EnsureSection(section);
                    continue;
                }

                var index = line.IndexOf('=');
                if (index <= 0)
                {
                    continue;
                }

                var key = line.Substring(0, index).Trim();
                var value = line.Substring(index + 1).Trim();
                doc.Set(section, key, value);
            }
            return doc;
        }

        public void Save(string path, string header)
        {
            using (var writer = new StreamWriter(path, false))
            {
                if (!string.IsNullOrEmpty(header))
                {
                    writer.WriteLine(header.TrimEnd('\r', '\n'));
                    writer.WriteLine();
                }

                foreach (var section in _sectionOrder)
                {
                    writer.WriteLine("[" + section + "]");
                    foreach (var pair in _sections[section])
                    {
                        writer.WriteLine(pair.Key + "=" + pair.Value);
                    }
                    writer.WriteLine();
                }
            }
        }

        public void Set(string section, string key, string value)
        {
            EnsureSection(section);
            _sections[section][key] = value ?? "";
        }

        public string GetString(string section, string key, string fallback)
        {
            Dictionary<string, string> values;
            string value;
            if (_sections.TryGetValue(section, out values) && values.TryGetValue(key, out value))
            {
                return value;
            }
            return fallback;
        }

        public int GetInt(string section, string key, int fallback)
        {
            var text = GetString(section, key, null);
            int value;
            if (text != null && int.TryParse(text, NumberStyles.Integer, CultureInfo.InvariantCulture, out value))
            {
                return value;
            }
            return fallback;
        }

        public float GetFloat(string section, string key, float fallback)
        {
            var text = GetString(section, key, null);
            float value;
            if (text != null && float.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out value))
            {
                return value;
            }
            return fallback;
        }

        public bool GetBool(string section, string key, bool fallback)
        {
            var text = GetString(section, key, null);
            if (text == null)
            {
                return fallback;
            }

            if (text == "1" || text.Equals("true", StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }
            if (text == "0" || text.Equals("false", StringComparison.OrdinalIgnoreCase))
            {
                return false;
            }
            return fallback;
        }

        private void EnsureSection(string section)
        {
            if (section == null)
            {
                section = "";
            }
            if (!_sections.ContainsKey(section))
            {
                _sections[section] = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                _sectionOrder.Add(section);
            }
        }
    }
}
