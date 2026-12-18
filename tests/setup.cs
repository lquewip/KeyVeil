// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Windows;
using System.Windows.Media;
using System.IO;
using System.Linq;
using System.ComponentModel;
using System.Reflection;
using System.Runtime.InteropServices;
using Result = Plugin.Result;

class SetupTests
{
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern bool CreateHardLink(string path, string existing, IntPtr security);

    static readonly string root = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "설치-" + Guid.NewGuid().ToString("N"));
    static Result Run(bool modern, bool remove)
    {
        using (var plugin = new Plugin(root)) return plugin.Apply(modern, remove);
    }
    static void Check(bool ok)
    {
        if (!ok) throw new Exception("Failed setup assertion");
    }
    static void ExpectError(Action action, int code)
    {
        try { action(); }
        catch (Win32Exception e) when (e.NativeErrorCode == code) { return; }
        catch (InvalidDataException) when (code == -1) { return; }
        throw new Exception("Expected failure " + code);
    }
    [STAThread]
    static void Main(string[] args)
    {
        try { RunTests(args); }
        catch (Exception e) { Console.WriteLine(e.Message+" "+e.StackTrace); Environment.Exit(1); }
    }
    static void RunTests(string[] args)
    {
        Setup.Preview(true);
        Setup.Preview(false);
        using (var linked = new Plugin(Path.GetFullPath(args[2])))
            ExpectError(() => linked.Apply(true,false),-1);
        Console.WriteLine("PASS directory junction blocked");
        var bytes = File.ReadAllBytes(args[0]);
        var exe = Assembly.ReflectionOnlyLoadFrom(args[1]);
        using (var stream = exe.GetManifestResourceStream("keyveil.dll"))
        using (var reader = new BinaryReader(stream))
            Check(stream.Length == bytes.Length && bytes.SequenceEqual(reader.ReadBytes(bytes.Length)));
        Check(!Plugin.Modern(new Version("32.0.0")) && Plugin.Modern(new Version("33.0.0")));
        Directory.CreateDirectory(root);
        try
        {
            foreach (var modern in new[] { false, true })
            {
                string folder = Path.Combine(root, @"obs-studio\plugins\keyveil");
                string file = Path.Combine(folder, modern ? "keyveil.dll" : @"bin\64bit\keyveil.dll");
                Check(Run(modern,true) == Result.Missing);
                using (var interrupted = new Plugin(root))
                {
                    interrupted.DuringWrite = () => {
                        Check(!File.Exists(file));
                        ExpectError(() => Run(!modern,false),32);
                        throw new OperationCanceledException();
                    };
                    try { interrupted.Apply(modern,false); throw new Exception("Expected abort"); }
                    catch (OperationCanceledException) { }
                }
                Check(!File.Exists(file) && !Directory.GetFiles(folder,"*.tmp",SearchOption.AllDirectories).Any());
                using (var race = new Plugin(root))
                {
                    race.DuringWrite = () => File.WriteAllText(file,"must survive");
                    try { race.Apply(modern,false); throw new Exception("Expected rename failure"); }
                    catch (Win32Exception e) when (e.NativeErrorCode == 183 || e.NativeErrorCode == 80) { }
                }
                Check(File.ReadAllText(file) == "must survive" && !Directory.GetFiles(folder,"*.tmp",SearchOption.AllDirectories).Any());
                File.Delete(file);
                Check(Run(modern,false) == Result.Installed);
                Check(Run(!modern,false) == Result.OtherLayout);
                Console.WriteLine("PASS interrupted write, concurrent layouts, no-clobber publish, other layout exclusion");
                Check(Directory.Exists(Path.Combine(folder,"data")) && File.ReadAllBytes(file).SequenceEqual(bytes));
                Check(Run(modern,false) == Result.Present);
                using (var brief = File.Open(file,FileMode.Open,FileAccess.Read,FileShare.None))
                using (var retry = new Plugin(root))
                {
                    bool retried = false;
                    retry.DuringRetry = () => { brief.Dispose(); retried = true; };
                    Check(retry.Apply(modern,false) == Result.Present && retried);
                }
                using (File.Open(file,FileMode.Open,FileAccess.Read,FileShare.None))
                    ExpectError(() => Run(modern,true),32);
                File.SetAttributes(file, FileAttributes.ReadOnly);
                try { ExpectError(() => Run(modern,true),5); }
                finally { File.SetAttributes(file, FileAttributes.Normal); }
                string link = Path.Combine(root,"copy.dll");
                Check(CreateHardLink(link,file,IntPtr.Zero));
                ExpectError(() => Run(modern,true),-1);
                File.Delete(link);
                Check(Run(modern,true) == Result.Removed && !File.Exists(file));
                var changed = (byte[])bytes.Clone();
                changed[0] ^= 1;
                File.WriteAllBytes(file,changed);
                Check(Run(modern,false) == Result.Conflict && Run(modern,true) == Result.Conflict);
                Check(File.ReadAllBytes(file).SequenceEqual(changed));
                File.Delete(file);
                Console.WriteLine("PASS layout, bytes, reinstall, lock, read-only, hardlink, remove, conflict: " + file);
            }
        }
        finally { Directory.Delete(root,true); }
    }
}


internal sealed partial class Setup {
    internal static void Preview(bool ko)
    {
        var window = new Setup();
        window.korean = ko;
        window.Render();
        window.body.Measure(new Size(530,double.PositiveInfinity));
        var size = new Size(530,Math.Ceiling(window.body.DesiredSize.Height));
        window.body.Arrange(new Rect(size));
        window.body.UpdateLayout();
        var bmp = new System.Windows.Media.Imaging.RenderTargetBitmap(530,(int)size.Height,96,96,PixelFormats.Pbgra32);
        var visual = new DrawingVisual();
        using (var dc = visual.RenderOpen())
        {
            dc.DrawRectangle(Ink,null,new Rect(size));
            var brush = new VisualBrush(window.body);
            dc.DrawRectangle(brush,null,new Rect(28,24,window.body.ActualWidth,window.body.ActualHeight));
        }
        bmp.Render(visual);
        var encoder = new System.Windows.Media.Imaging.PngBitmapEncoder();
        encoder.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(bmp));
        using (var output = File.Create(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,ko ? "ko.png" : "en.png"))) encoder.Save(output);
        window.Close();
    }
}
