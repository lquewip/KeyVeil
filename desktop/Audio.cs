// SPDX-License-Identifier: MIT
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;

[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.AssemblyDirectory | DllImportSearchPath.System32)]

namespace KeyVeil
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    internal struct Device
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 1024)] public string Id;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)] public string Name;
        public int IsDefault;
        public Device(string id, string name, bool primary = false)
        {
            Id = id;
            Name = name;
            IsDefault = primary ? 1 : 0;
        }
        public override string ToString() { return Name; }
        // A hint for the configuration guide, never grounds for auto-selecting a device.
        private string CableId
        {
            get
            {
                const RegexOptions flags = RegexOptions.IgnoreCase | RegexOptions.CultureInvariant;
                string name = Name ?? "";
                var device = Regex.Match(name, @"\(VB-Audio (?:Virtual )?Cable[- ]+([A-D])\)$", flags);
                if (device.Success) return device.Groups[1].Value.ToUpperInvariant();
                var label = Regex.Match(name, @"\bCABLE(?:[- ]+([A-D]))? (?:Input|In 16ch|Output|Out 16ch)\b", flags);
                if (label.Success) return label.Groups[1].Value.ToUpperInvariant();
                return Regex.IsMatch(name, @"\(VB-Audio Virtual Cable\)$", flags) ? "" : null;
            }
        }
        public bool Cable { get { return CableId != null; } }
        public bool StandardCableInput
        {
            get
            {
                return Regex.IsMatch(Name ?? "", @"^CABLE(?:[- ]+[A-D])? (?:Input|In 16ch) \(VB-Audio (?:Virtual )?Cable(?:[- ]+[A-D])?\)$",
                    RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
            }
        }
        public bool Virtual
        {
            get { return Cable || Regex.IsMatch(Name ?? "", @"VB-Audio|Voicemeeter|Virtual Audio Cable|Virtual Cable|BlackHole", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant); }
        }
        internal static bool SameCable(Device input, Device output)
        {
            var id = input.CableId;
            return id != null && id == output.CableId;
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct Stats
    {
        public ulong Detections, Decoys, Underruns, Overruns;
        public float InputPeak, OutputPeak;
        public int State, Error, SampleRate, LatencyMs;
        public uint CalibrationHits, ToneCode, ElapsedMs;
    }

    internal interface IAudio
    {
        Device[] Devices(bool capture);
        int Start(Options o);
        int Preview(string device, Options o);
        int Calibrate(string device);
        void Update(Options o);
        Stats Poll();
        void Stop();
    }

    internal sealed class Wasapi : IAudio
    {
        private const string Library = "KeyVeil.Audio.dll";
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int kv_version();
        public Wasapi()
        {
            if (kv_version() != 1 || Marshal.SizeOf(typeof(Device)) != 3076 || Marshal.SizeOf(typeof(Stats)) != 72)
                throw new BadImageFormatException("Audio ABI");
        }
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int kv_devices(int capture, IntPtr dest, int capacity);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int kv_start(string input, string output, string monitor, float sensitivity, float strength, int profile, int guard, float volume, uint toneCode, int quiet);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int kv_preview(string output, float sensitivity, float strength, int profile, int guard, float volume, uint toneCode, int quiet);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int kv_calibrate(string input);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern void kv_update(float sensitivity, float strength, int profile, int guard, float volume, uint toneCode, int quiet);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern void kv_stats(out Stats stats);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern void kv_stop();

        public Device[] Devices(bool capture)
        {
            const int capacity = 256;
            int size = Marshal.SizeOf(typeof(Device));
            IntPtr dest = Marshal.AllocHGlobal(size * capacity);
            try
            {
                int n = kv_devices(capture ? 1 : 0, dest, capacity);
                if (n < 0) throw new COMException("Device list", n);
                var list = new List<Device>();
                for (int i = 0; i < Math.Min(n, capacity); i++)
                {
                    var item = (Device)Marshal.PtrToStructure(IntPtr.Add(dest, i * size), typeof(Device));
                    if (String.IsNullOrEmpty(item.Id) || String.IsNullOrEmpty(item.Name)) continue;
                    list.Add(item);
                }
                return list.ToArray();
            }
            finally { Marshal.FreeHGlobal(dest); }
        }
        public int Start(Options o)
        {
            return kv_start(o.Input, o.Output, o.MonitorOn ? o.Monitor : null, o.Sensitivity / 100f,
                o.Strength / 100f, o.Profile, o.Guard ? 1 : 0, o.Volume / 100f, o.ActiveTone, o.Quiet ? 1 : 0);
        }
        public int Preview(string device, Options o)
        {
            return kv_preview(device, o.Sensitivity / 100f, o.Strength / 100f, o.Profile, o.Guard ? 1 : 0, o.Volume / 100f, o.ActiveTone, o.Quiet ? 1 : 0);
        }
        public void Update(Options o)
        {
            kv_update(o.Sensitivity / 100f, o.Strength / 100f, o.Profile, o.Guard ? 1 : 0, o.Volume / 100f, o.ActiveTone, o.Quiet ? 1 : 0);
        }
        public int Calibrate(string device) { return kv_calibrate(device); }
        public Stats Poll() { Stats stats; kv_stats(out stats); return stats; }
        public void Stop() { kv_stop(); }
    }
}
