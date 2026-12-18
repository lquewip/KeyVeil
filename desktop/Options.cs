// SPDX-License-Identifier: MIT
using System;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Xml;
using System.Xml.Linq;
using Microsoft.Win32;

namespace KeyVeil
{
    // Persist device IDs and user preferences only. A saved route alone is
    // never permission to start the microphone.
    internal sealed class Options
    {
        public string Input = "", Output = "", Monitor = "", AutoRoute = "";
        public bool MonitorOn, Guard, Quiet;
        public bool Custom;
        public uint ToneCode;
        public uint ActiveTone { get { return Custom && IsTone(ToneCode) ? ToneCode : 0; } }
        public static bool IsTone(uint code)
        {
            return code >= 100000 && code <= 999999 && (code / 100) % 100 >= 10 && code % 100 >= 10;
        }
        public bool Korean = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ko";
        public int Sensitivity = 58, Strength = 65, Profile, Volume = 20;
        public bool TrayOnClose = true;
        public Options Copy() { return (Options)MemberwiseClone(); }

        public string RouteFingerprint()
        {
            using (var hash = SHA256.Create())
                return Convert.ToBase64String(hash.ComputeHash(Encoding.UTF8.GetBytes(Input + "\0" + Output + "\0" +
                    (MonitorOn ? Monitor : ""))));
        }
        public bool MayResume
        {
            get
            {
                return !String.IsNullOrEmpty(Input) && !String.IsNullOrEmpty(Output) &&
                       (!MonitorOn || (!String.IsNullOrEmpty(Monitor) && Monitor != Output)) &&
                       AutoRoute == RouteFingerprint();
            }
        }
        public static string FilePath
        {
            get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "KeyVeil", "preferences.xml"); }
        }

        public static Options Read(string path)
        {
            var o = new Options();
            try
            {
                XElement root;
                using (var xml = XmlReader.Create(path, new XmlReaderSettings
                {
                    MaxCharactersInDocument = 32768, DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null
                }))
                    root = XElement.Load(xml);
                if (root.Name != "KeyVeil") return o;
                Func<string, string> get = key => (string)root.Element(key) ?? "";
                Func<string, int, int, int, int> number = (key, min, max, fallback) => {
                    int n;
                    return Int32.TryParse(get(key), NumberStyles.Integer, CultureInfo.InvariantCulture, out n)
                        && min <= n && n <= max ? n : fallback;
                };
                o.Input = get("Input");
                o.Output = get("Output");
                o.Monitor = get("Monitor");
                o.MonitorOn = get("MonitorOn") == "true";
                o.Guard = get("Guard") == "true";
                o.Quiet = get("Quiet") == "true";
                uint tone;
                if (UInt32.TryParse(get("ToneCode"), out tone) && IsTone(tone)) o.ToneCode = tone;
                o.Custom = o.ToneCode != 0 && get("Custom") == "true";
                o.TrayOnClose = get("TrayOnClose") != "false";
                if (get("Language") == "ko" || get("Language") == "en") o.Korean = get("Language") == "ko";
                o.Sensitivity = number("Sensitivity", 0, 100, 58);
                o.Strength = number("Strength", 1, 100, 65);
                o.Profile = number("Profile", 0, 2, 0);
                o.Volume = number("Volume", 0, 100, 20);
                o.AutoRoute = get("AutoRoute");
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException ||
                ex is XmlException || ex is System.Security.SecurityException || ex is ArgumentException)
            {
                return new Options();
            }
            return o;
        }

        public bool Save(string path)
        {
            string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                var root = new XElement("KeyVeil",
                    new XElement("Input", Input), new XElement("Output", Output),
                    new XElement("Monitor", Monitor), new XElement("MonitorOn", MonitorOn),
                    new XElement("Sensitivity", Sensitivity), new XElement("Strength", Strength),
                    new XElement("Profile", Profile), new XElement("Volume", Volume), new XElement("Guard", Guard),
                    new XElement("Custom", Custom), new XElement("ToneCode", ToneCode),
                    new XElement("Quiet", Quiet),
                    new XElement("TrayOnClose", TrayOnClose), new XElement("Language", Korean ? "ko" : "en"),
                    new XElement("AutoRoute", AutoRoute));
                root.Save(temp);
                if (File.Exists(path)) File.Replace(temp, path, null);
                else File.Move(temp, path);
                return true;
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException ||
                ex is XmlException || ex is System.Security.SecurityException || ex is ArgumentException)
            {
                try { File.Delete(temp); } catch { }
                return false;
            }
        }
    }

    internal static class SignIn
    {
        private const string Key = @"Software\Microsoft\Windows\CurrentVersion\Run";
        private const string Name = "KeyVeil";
        private static string Command
        {
            get { return "\"" + System.Reflection.Assembly.GetExecutingAssembly().Location + "\" --background"; }
        }
        public static bool Enabled()
        {
            try
            {
                using (var key = Registry.CurrentUser.OpenSubKey(Key))
                    return key != null && String.Equals(key.GetValue(Name) as string, Command, StringComparison.OrdinalIgnoreCase);
            }
            catch (Exception) { return false; }
        }
        // A previous portable copy may still be registered. Only the exact
        // command above can auto-start this copy, but the user can turn a
        // previous KeyVeil registration off after moving the application.
        internal static bool Owns(string value)
        {
            if (string.IsNullOrEmpty(value)) return false;
            if (String.Equals(value, Command, StringComparison.OrdinalIgnoreCase)) return true;
            const string suffix = "\\KeyVeil.exe\" --background";
            return value.StartsWith("\"", StringComparison.Ordinal) && value.Length > suffix.Length + 3 &&
                value.EndsWith(suffix, StringComparison.OrdinalIgnoreCase) &&
                value.IndexOf('"', 1) == value.Length - "\" --background".Length;
        }
        public static bool Registered()
        {
            try
            {
                using (var key = Registry.CurrentUser.OpenSubKey(Key))
                    return key != null && Owns(key.GetValue(Name) as string);
            }
            catch (Exception) { return false; }
        }
        public static bool Set(bool enabled)
        {
            try
            {
                using (var key = Registry.CurrentUser.CreateSubKey(Key))
                {
                    var prior = key.GetValue(Name);
                    if (prior != null && !Owns(prior as string)) return false;
                    if (enabled) key.SetValue(Name, Command, RegistryValueKind.String);
                    else if (prior != null) key.DeleteValue(Name, false);
                }
                return enabled ? Enabled() : !Registered();
            }
            catch (Exception) { return false; }
        }
    }
}
