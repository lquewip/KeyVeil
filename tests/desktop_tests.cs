// SPDX-License-Identifier: MIT
using System;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace KeyVeil
{
    internal class UiTests
    {
        private static string Root { get { return AppDomain.CurrentDomain.BaseDirectory; } }
        private static void Check(bool ok, string what)
        {
            if (!ok) throw new Exception(what);
        }
        private sealed class Fake : IAudio
        {
            public int Starts, Stops, Updates, PreviewCount, Calibrations, Gain;
            public bool Gone;
            public Stats Next = new Stats { State = 2, Detections = 12, Decoys = 37, InputPeak = .115f, OutputPeak = .29f, SampleRate = 48000, LatencyMs = 46 };
            public Device[] Devices(bool capture)
            {
                if (Gone) return new Device[0];
                return capture
                    ? new[] { new Device("mic", "Microphone (USB Audio)", true), new Device("aux", "CABLE Output (VB-Audio Virtual Cable)") }
                    : new[] { new Device("virtual", "CABLE Input (VB-Audio Virtual Cable)"), new Device("a", "Headphones (USB Audio)", true) };
            }
            public int Start(Options o) { ++Starts; return 0; }
            public void Stop() { ++Stops; }
            public void Update(Options o) { ++Updates; Gain = o.Volume; }
            public Stats Poll() { return Next; }
            public int Preview(string device, Options o)
            {
                Check(device == "a", "local preview only");
                Gain = o.Volume;
                ++PreviewCount;
                return 0;
            }
            public int Calibrate(string device)
            {
                Check(device == "mic", "capture-only sample");
                ++Calibrations;
                return 0;
            }
        }
        // Render the real resource tree in isolation. The tests never show a
        // tray icon, open an audio stream, or read/write user preferences.
        private static void Snapshot(Window w, string file, int width, int height)
        {
            var root = (FrameworkElement)w.Content;
            root.Width = width;
            root.Height = height;
            root.Measure(new Size(width, height));
            root.Arrange(new Rect(0, 0, width, height));
            root.UpdateLayout();
            var frame = new DrawingVisual();
            using (var drawing = frame.RenderOpen())
            {
                drawing.DrawRectangle(w.Background, null, new Rect(0, 0, width, height));
                drawing.DrawRectangle(new VisualBrush(root) { AutoLayoutContent = false, Stretch = Stretch.None, AlignmentX = AlignmentX.Left, AlignmentY = AlignmentY.Top },
                    null, new Rect(0, 0, width, height));
            }
            var bmp = new RenderTargetBitmap(width, height, 96, 96, PixelFormats.Pbgra32);
            bmp.Render(frame);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(bmp));
            using (var stream = File.Create(Path.Combine(Root, file + ".png"))) png.Save(stream);
        }
        private static void Click(Window win, string name)
        {
            var b = win.Get<Button>(name);
            Check(b.IsEnabled, "Cannot click disabled " + name);
            b.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        }
        private static void Desktop(bool ko)
        {
            string lang = ko ? "-ko" : "-en";
            var fake = new Fake();
            var o = new Options { Korean = ko };
            var detached = new Options { Korean = ko, Input = "absent", Output = "virtual", Monitor = "a" };
            using (var view = new MainView(fake, detached, true))
            {
                var w = view.Window;
                w.Get<CheckBox>("MonitorOn").IsChecked = true;
                w.Get<CheckBox>("MonitorOn").IsChecked = false;
                Click(w, "Refresh");
                Check(detached.Input == "absent" && w.Get<ComboBox>("Input").SelectedIndex == -1 &&
                      !w.Get<Button>("Power").IsEnabled, "do not replace an absent microphone");
                w.Close();
            }
            using (var app = new MainView(fake, o, true))
            {
                var w = app.Window;
                var power = w.Get<Button>("Power");
                var output = w.Get<ComboBox>("Output");
                var mic = w.Get<ComboBox>("Input");
                var mon = w.Get<ComboBox>("Monitor");
                var listen = w.Get<CheckBox>("MonitorOn");
                Check(fake.Starts == 0 && mic.SelectedIndex == 0 && output.SelectedIndex == -1 && !power.IsEnabled, "startup cannot start or guess output");
                Snapshot(w, "idle" + lang, 880, 712);
                output.SelectedIndex = 0;
                Check(power.IsEnabled && o.Output == "virtual", "explicit output");
                mic.SelectedIndex = 1;
                Check(!power.IsEnabled, "prevent cable loop");
                mic.SelectedIndex = 0;
                listen.IsChecked = true;
                Check(!power.IsEnabled, "missing monitor");
                mon.SelectedIndex = 0;
                Check(!power.IsEnabled, "duplicate sinks");
                mon.SelectedIndex = 1;
                Check(power.IsEnabled && o.Monitor == "a", "two different sinks");
                Snapshot(w, "routed" + lang, 880, 712);
                listen.IsChecked = false;
                Click(w, "Power");
                app.Poll();
                Check(fake.Starts == 1 && !output.IsEnabled && w.Get<TextBlock>("Decoys").Text == "37", "start and stats");
                w.Get<Slider>("Sensitivity").Value = 84;
                Check(o.Sensitivity == 84 && fake.Updates == 1, "live sensitivity");
                w.Get<Slider>("Sensitivity").Value = 58;
                Snapshot(w, "active" + lang, 880, 712);
                Snapshot(w, "compact" + lang, 750, 540);
                Click(w, "Power");
                Check(fake.Stops == 1 && output.IsEnabled, "stop");
                Click(w, "Power");
                fake.Next = new Stats { State = 3, Error = unchecked((int)0x88890004) };
                app.Poll();
                Check(fake.Stops == 2 && output.IsEnabled && w.Get<TextBlock>("StateDetail").Text.Contains("88890004"), "device loss");
                fake.Gone = true;
                Click(w, "Refresh");
                Check(!power.IsEnabled && output.SelectedIndex == -1, "unplugged endpoints");
                fake.Gone = false;
                Click(w, "Refresh");
                Check(power.IsEnabled && output.SelectedIndex == 0, "same endpoints restored");
                w.Close();
            }
            using (var view = new MainView(new Fake(), new Options
            {
                Korean = ko, Input = "mic", Output = "virtual", MonitorOn = true, Monitor = "a",
                ToneCode = 295440, Custom = true
            }, true))
            {
                var w = view.Window;
                Check(w.Get<RadioButton>("Custom").IsChecked == true, "saved timbre");
                Snapshot(w, "custom" + lang, 750, 712);
                w.Close();
            }
        }
        private static void WaitForDialog(Window dialog)
        {
            var frame = new DispatcherFrame();
            int tries = 0;
            var timeout = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(40) };
            timeout.Tick += (s, e) =>
            {
                if (dialog.Get<Button>("Action").IsEnabled || ++tries >= 50) frame.Continue = false;
            };
            timeout.Start();
            Dispatcher.PushFrame(frame);
            timeout.Stop();
            Check(tries < 50, "sample result timeout");
        }
        private static void Dialogs(bool ko)
        {
            string lang = ko ? "-ko" : "-en";
            var fake = new Fake();
            var settings = new Options { Korean = ko, Volume = 45, Input = "mic", Output = "virtual" };
            Action<Window> inspect = null;
            using (var app = new MainView(fake, settings, true, d => inspect(d)))
            {
                var w = app.Window;
                inspect = d =>
                {
                    Snapshot(d, "Guide" + lang, 492, 580);
                    Click(d, "Action");
                };
                Click(w, "Help");
                Click(w, "Power");
                app.Poll();
                inspect = d =>
                {
                    Snapshot(d, "Preferences" + lang, 492, 580);
                    Click(w, "Power");
                    Check(fake.Stops == 1, "stop priority while child is open");
                    d.Get<CheckBox>("Quiet").IsChecked = true;
                    Check(!d.Get<CheckBox>("Guard").IsEnabled, "quiet disables decoys");
                    Click(d, "Action");
                };
                Click(w, "Preferences");
                Check(settings.Quiet, "quiet saved");
                inspect = d =>
                {
                    d.Get<ComboBox>("PreviewOutput").SelectedIndex = 0;
                    Snapshot(d, "Preview" + lang, 492, 395);
                    Click(d, "Action");
                    Check(fake.Gain == 25, "low preview default");
                    d.Get<Slider>("PreviewVolume").Value = 0;
                    Check(fake.Gain == 0 && settings.Volume == 45, "isolated live preview level");
                    Click(d, "CancelAction");
                };
                Click(w, "Preview");
                Check(fake.Stops == 2 && fake.PreviewCount == 1 && fake.Calibrations == 0 && fake.Starts == 1, "preview cancellation");
                inspect = d =>
                {
                    d.Get<ComboBox>("PreviewOutput").SelectedIndex = 0;
                    fake.Next = new Stats { State = 3, Error = unchecked((int)0x80070005) };
                    Click(d, "Action");
                    WaitForDialog(d);
                    Check(d.Get<TextBlock>("ProgressLabel").Text.Contains("80070005"), "preview error");
                    fake.Next = new Stats { State = 0, ElapsedMs = 6000 };
                    Click(d, "Action");
                    WaitForDialog(d);
                    Click(d, "CancelAction");
                };
                Click(w, "Preview");
                Check(fake.Stops == 4 && fake.PreviewCount == 3, "preview retry and finish");
                inspect = d =>
                {
                    fake.Next = new Stats { State = 0, ElapsedMs = 8000, CalibrationHits = 3 };
                    Snapshot(d, "Calibrate" + lang, 492, 366);
                    Click(d, "Action");
                    WaitForDialog(d);
                    Check(settings.ToneCode == 0, "insufficient contacts");
                    fake.Next = new Stats { State = 0, ElapsedMs = 8000, CalibrationHits = 17, ToneCode = 635478 };
                    Click(d, "Action");
                    WaitForDialog(d);
                    Check(d.Get<TextBlock>("ToneLabel").Text.Contains("635478") && settings.ToneCode == 0, "uncommitted timbre");
                    Click(d, "CancelAction");
                };
                Click(w, "Calibrate");
                Check(settings.ToneCode == 0, "discard calibration");
                inspect = d =>
                {
                    Click(d, "Action");
                    WaitForDialog(d);
                    Snapshot(d, "Matched" + lang, 492, 405);
                    Click(d, "Action");
                };
                Click(w, "Calibrate");
                Check(settings.ActiveTone == 635478 && fake.Calibrations == 3 && fake.Stops == 7, "apply calibration");
                inspect = d => Click(d, "Forget");
                Click(w, "Calibrate");
                Check(settings.ActiveTone == 0 && !settings.Custom, "forget calibration");
                w.Get<ComboBox>("Output").SelectedIndex = 1;
                inspect = d => Click(d, "CancelAction");
                Click(w, "Power");
                Check(fake.Starts == 1, "local playback requires positive confirmation");
                w.Close();
            }
        }
        private static void Preferences()
        {
            Check(SignIn.Owns("\"D:\\Apps\\Previous version\\KeyVeil.exe\" --background"), "previous copy");
            Check(!SignIn.Owns("\"D:\\Apps\\Other.exe\" --background") &&
                  !SignIn.Owns("\"D:\\Apps\\KeyVeil.exe\" --other"), "do not touch unrelated entries");
            Check(Device.SameCable(new Device("1", "Discord Mic (VB-Audio Virtual Cable)"),
                new Device("2", "KeyVeil Output (VB-Audio Virtual Cable)")), "renamed cable loop");
            Check(!Device.SameCable(new Device("1", "CABLE-A Output (VB-Audio Cable A)"),
                new Device("2", "CABLE-B Input (VB-Audio Cable B)")), "different cables");
            Check(!new Device("3", "Speakers (Voicemeeter monitor)").StandardCableInput, "ambiguous playback warning");
            string file = Path.Combine(Root, "test-options.xml");
            var o = new Options { Input = "mic", Output = "dst", Monitor = "hp", MonitorOn = true, Volume = 24, Guard = true, ToneCode = 578270, Custom = true };
            Check(!o.MayResume, "opt-in required");
            o.AutoRoute = o.RouteFingerprint();
            Check(o.Save(file) && o.Save(file), "atomic preferences");
            var loaded = Options.Read(file);
            Check(loaded.MayResume && loaded.MonitorOn && loaded.Guard && loaded.ActiveTone == 578270 && loaded.Volume == 24, "roundtrip");
            loaded.Output = "changed";
            Check(!loaded.MayResume, "no resume after route change");
            File.WriteAllText(file, "<KeyVeil><Strength>0</Strength><ToneCode>120000</ToneCode><AutoRoute>true</AutoRoute></KeyVeil>");
            var invalid = Options.Read(file);
            Check(invalid.Strength == 65 && invalid.ToneCode == 0 && !invalid.MayResume, "range check");
            File.WriteAllText(file, "<not closed");
            Check(!Options.Read(file).MayResume, "broken preferences");
            File.Delete(file);
        }
        [STAThread]
        private static int Main()
        {
            try
            {
                new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
                Ui.Initialize();
                Preferences();
                Desktop(true);
                Desktop(false);
                Dialogs(true);
                Dialogs(false);
                var api = new Wasapi();
                var inputs = api.Devices(true);
                var outputs = api.Devices(false);
                Check(inputs.Concat(outputs).All(d => d.Id != "" && d.Name != ""), "enumeration");
                Check(api.Poll().State == 0, "no audio");
                Console.WriteLine("UI ok: EN/KO, interop, selection, monitor, live updates, removal, resume, XML, rendering. No streams opened.");
                return 0;
            }
            catch (Exception e) { Console.Error.WriteLine(e); return 1; }
        }
    }
}
