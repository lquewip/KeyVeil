// SPDX-License-Identifier: MIT
using System;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;
using Forms = System.Windows.Forms;

namespace KeyVeil
{
    internal sealed partial class MainView : IDisposable
    {
        internal readonly Window Window;
        private readonly IAudio audio;
        private readonly Options options;
        private readonly bool testing, ko;
        private readonly ComboBox input, output, monitor;
        private readonly Slider sensitivity, strength, volume;
        private readonly CheckBox monitorOn;
        private readonly RadioButton[] profiles;
        private readonly Level inLevel, outLevel;
        private readonly Button power;
        private readonly DispatcherTimer timer, saveTimer;
        private Device[] renders = new Device[0];
        private Forms.NotifyIcon tray;
        private Forms.ToolStripMenuItem trayPower;
        private System.Drawing.Icon icon;
        private Window child;
        private readonly Action<Window> present;
        private bool updating, quitting, running, connected, warned, dirty;
        private string error;
        private Stats last;
        private int ticks;
        private string L(string korean, string english) { return ko ? korean : english; }
        private T C<T>(string name) where T : FrameworkElement { return Window.Get<T>(name); }
        private Button Button(string name) { return C<Button>(name); }
        private TextBlock Text(string name) { return C<TextBlock>(name); }

        public MainView(IAudio backend, Options o, bool test, Action<Window> showDialog = null)
        {
            audio = backend;
            options = o;
            testing = test;
            present = showDialog ?? (dialog => dialog.ShowDialog());
            ko = o.Korean;
            Window = (Window)Ui.Load("Main", ko);
            Ui.Fit(Window);
            input = C<ComboBox>("Input");
            output = C<ComboBox>("Output");
            monitor = C<ComboBox>("Monitor");
            monitorOn = C<CheckBox>("MonitorOn");
            volume = C<Slider>("Volume");
            sensitivity = C<Slider>("Sensitivity");
            strength = C<Slider>("Strength");
            profiles = new[] { C<RadioButton>("Balanced"), C<RadioButton>("Mechanical"),
                               C<RadioButton>("Soft"), C<RadioButton>("Custom") };
            power = Button("Power");
            inLevel = new Level(C<Grid>("InputMeter"), Text("InputDb"), Ui.Hex("#91B7FC"));
            outLevel = new Level(C<Grid>("OutputMeter"), Text("OutputDb"), Ui.Color("Accent"));
            timer = new DispatcherTimer(DispatcherPriority.Background) { Interval = TimeSpan.FromMilliseconds(60) };
            timer.Tick += (s, e) => Poll();
            saveTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(450) };
            saveTimer.Tick += (s, e) => Save();
            sensitivity.Value = o.Sensitivity;
            strength.Value = o.Strength;
            volume.Value = o.Volume;
            monitorOn.IsChecked = o.MonitorOn;
            UpdateTone();
            foreach (var c in new[] { input, output, monitor }) c.SelectionChanged += (s, e) => RouteChanged();
            foreach (var slider in new[] { sensitivity, strength, volume }) slider.ValueChanged += (s, e) => ChangeEffects();
            foreach (var profile in profiles) profile.Checked += (s, e) => ChangeEffects();
            monitorOn.Checked += (s, e) => RouteChanged();
            monitorOn.Unchecked += (s, e) => RouteChanged();
            power.Click += (s, e) => Toggle();
            Button("Refresh").Click += (s, e) => Refresh();
            Button("CloseApp").Click += (s, e) => Window.Close();
            Window.CommandBindings.Add(new CommandBinding(ApplicationCommands.Close, (s, e) => Shutdown()));
            Window.InputBindings.Add(new KeyBinding(ApplicationCommands.Close, Key.Q, ModifierKeys.Control));
            Button("Minimize").Click += (s, e) => Window.WindowState = WindowState.Minimized;
            Button("HideApp").Click += (s, e) => Hide();
            Button("Preview").Click += (s, e) => SampleDialog(false);
            Button("Calibrate").Click += (s, e) => SampleDialog(true);
            Button("Help").Click += (s, e) => Guide();
            Button("Preferences").Click += (s, e) => Preferences();
            Window.Closing += (s, e) =>
            {
                if (quitting || testing) return;
                if (options.TrayOnClose && tray != null)
                {
                    e.Cancel = true;
                    Hide();
                }
                else
                {
                    quitting = true;
                    Window.Dispatcher.BeginInvoke(new Action(Shutdown));
                }
            };
            Window.StateChanged += (s, e) =>
            {
                C<Border>("Outline").Padding = Window.WindowState == WindowState.Maximized
                    ? new Thickness(SystemParameters.ResizeFrameVerticalBorderWidth + 4) : new Thickness(0);
            };
            WriteValues();
            Refresh();
        }

        public void Launch(bool fromSignIn)
        {
            if (!testing) CreateTray();
            if (fromSignIn && options.MayResume && SignIn.Enabled() && Ready && Start(true)) return;
            Show();
        }
        public void Show()
        {
            if (quitting) return;
            if (!Window.IsVisible) Window.Show();
            if (Window.WindowState == WindowState.Minimized) Window.WindowState = WindowState.Normal;
            if (child != null) child.Activate();
            else Window.Activate();
        }
        private void Hide()
        {
            if (tray == null || child != null) return;
            Window.Hide();
            if (warned) return;
            warned = true;
            tray.ShowBalloonTip(3000, "KeyVeil",
                L("트레이 아이콘에서 열거나 종료할 수 있습니다.", "Open or quit KeyVeil from its tray icon."), Forms.ToolTipIcon.Info);
        }
        private void CreateTray()
        {
            icon = System.Drawing.Icon.ExtractAssociatedIcon(System.Reflection.Assembly.GetExecutingAssembly().Location);
            var menu = new Forms.ContextMenuStrip();
            menu.Items.Add(L("KeyVeil 열기", "Open KeyVeil"), null, (s, e) => Show());
            trayPower = new Forms.ToolStripMenuItem(L("마스킹 시작", "Start masking"));
            trayPower.Click += (s, e) => Toggle();
            menu.Items.Add(trayPower);
            menu.Items.Add(new Forms.ToolStripSeparator());
            menu.Items.Add(L("종료", "Quit"), null, (s, e) => Shutdown());
            tray = new Forms.NotifyIcon { Icon = icon, Text = "KeyVeil", ContextMenuStrip = menu, Visible = true };
            tray.MouseClick += (s, e) => { if (e.Button == Forms.MouseButtons.Left) Show(); };
            UpdateView();
        }
        public void Shutdown()
        {
            quitting = true;
            if (child != null) child.Close();
            Dispose();
            if (!testing) Application.Current.Shutdown();
        }
        public void Dispose()
        {
            timer.Stop();
            if (running) { audio.Stop(); running = connected = false; }
            Save();
            if (tray != null)
            {
                tray.Visible = false;
                tray.ContextMenuStrip.Dispose();
                tray.Dispose();
                tray = null;
            }
            if (icon != null) { icon.Dispose(); icon = null; }
        }

        private void Modified()
        {
            if (testing) return;
            dirty = true;
            saveTimer.Stop();
            saveTimer.Start();
        }
        private void Save()
        {
            saveTimer.Stop();
            if (!dirty || testing) return;
            if (options.Save(Options.FilePath)) dirty = false;
            else Text("PrivacyNote").Text = L("설정 저장 실패 · 폴더 권한을 확인하세요.", "Could not save preferences. Check folder permissions.");
        }
        private static Device Selected(ComboBox c) { return c.SelectedItem is Device ? (Device)c.SelectedItem : default(Device); }
        private static void Fill(ComboBox c, Device[] devices, string id, bool firstUse = false)
        {
            c.ItemsSource = devices;
            int selected = Array.FindIndex(devices, d => d.Id == id);
            if (selected == -1 && firstUse && String.IsNullOrEmpty(id) && devices.Length != 0)
            {
                selected = Array.FindIndex(devices, d => d.IsDefault != 0 && !d.Virtual);
                if (selected < 0) selected = Array.FindIndex(devices, d => !d.Virtual);
            }
            c.SelectedIndex = selected;
            c.ToolTip = Selected(c).Name;
        }
        private void Refresh()
        {
            if (running) return;
            updating = true;
            error = null;
            try
            {
                var microphones = audio.Devices(true);
                renders = audio.Devices(false);
                Fill(input, microphones, options.Input, true);
                Fill(output, renders, options.Output);
                Fill(monitor, renders, options.Monitor);
                // An unplugged endpoint remains unselected. Never replace it with
                // a system default, even when an auto-start route was saved.
                if (input.SelectedIndex >= 0) options.Input = Selected(input).Id;
                if (microphones.Length == 0)
                    input.Tag = L("활성 마이크가 없습니다", "No active microphone");
                else input.Tag = L("마이크 선택", "Choose a microphone");
                if (renders.Length == 0)
                    output.Tag = L("재생 장치가 없습니다", "No playback device");
                else output.Tag = L("가상 케이블 또는 재생 장치 선택", "Choose a virtual cable or playback device");
            }
            catch (COMException ex)
            {
                input.ItemsSource = output.ItemsSource = monitor.ItemsSource = null;
                renders = new Device[0];
                error = Failure(ex.ErrorCode);
            }
            finally { updating = false; }
            UpdateView();
        }
        private void RouteChanged()
        {
            if (updating || running) return;
            error = null;
            // A missing endpoint may still be the user's preferred device.
            // Editing a different field must not turn it into a first-run default.
            options.Input = Selected(input).Id ?? options.Input;
            options.Output = Selected(output).Id ?? options.Output;
            options.Monitor = Selected(monitor).Id ?? options.Monitor;
            options.MonitorOn = monitorOn.IsChecked == true;
            foreach (var c in new[] { input, output, monitor }) c.ToolTip = Selected(c).Name;
            if (options.AutoRoute.Length != 0 && !options.MayResume)
            {
                options.AutoRoute = "";
                if (!testing && SignIn.Registered()) SignIn.Set(false);
            }
            Modified();
            UpdateView();
        }
        private bool Loop
        {
            get { return Device.SameCable(Selected(input), Selected(output)) ||
                         (options.MonitorOn && Device.SameCable(Selected(input), Selected(monitor))); }
        }
        private bool Duplicate { get { return options.MonitorOn && output.SelectedIndex >= 0 && Selected(output).Id == Selected(monitor).Id; } }
        private bool Ready
        {
            get { return input.SelectedIndex >= 0 && output.SelectedIndex >= 0 && (!options.MonitorOn || monitor.SelectedIndex >= 0) && !Duplicate && !Loop; }
        }
        private void WriteValues()
        {
            Text("SensitivityValue").Text = options.Sensitivity.ToString() + "%";
            Text("StrengthValue").Text = options.Strength.ToString() + "%";
            Text("VolumeValue").Text = options.Volume.ToString() + "%";
        }
        private void UpdateTone()
        {
            bool wasUpdating = updating;
            updating = true;
            bool hasTone = Options.IsTone(options.ToneCode);
            profiles[3].Visibility = hasTone ? Visibility.Visible : Visibility.Collapsed;
            C<UniformGrid>("Profiles").Columns = hasTone ? 4 : 3;
            profiles[options.ActiveTone != 0 ? 3 : options.Profile].IsChecked = true;
            profiles[3].ToolTip = "OBS · " + options.ToneCode;
            Text("ToneSummary").Text = hasTone ? L("OBS 음색 코드  ", "OBS timbre code  ") + options.ToneCode :
                L("선택 사항  ·  8초간 음색 측정", "Optional  ·  8-second sound check");
            updating = wasUpdating;
        }
        private void ChangeEffects()
        {
            if (updating) return;
            options.Volume = (int)Math.Round(volume.Value);
            options.Sensitivity = (int)Math.Round(sensitivity.Value);
            options.Strength = (int)Math.Round(strength.Value);
            int index = Array.FindIndex(profiles, p => p.IsChecked == true);
            options.Custom = index == 3;
            if (index >= 0 && index < 3) options.Profile = index;
            WriteValues();
            if (running) audio.Update(options);
            Modified();
        }

        private void UpdateView()
        {
            string label, detail;
            Brush color = Ui.Color("Dim");
            var target = Selected(output);
            Text("OutputKind").Text = output.SelectedIndex < 0 ? "" : target.Virtual ? L("가상 장치", "Virtual device") : L("재생 장치", "Playback device");
            if (running)
            {
                color = connected ? Ui.Color("Accent") : Ui.Color("Warning");
                label = !connected ? L("장치 연결 중", "Connecting") :
                    options.Quiet ? L("타건음 감쇠 중", "Attenuation only") : L("마스킹 중", "Masking is on");
                detail = options.Quiet ? L("게임 모드 · 위장음 없이 타건음만 줄입니다.", "Game mode · Attenuation only, no decoys.") :
                    target.Cable ? L("통화 앱의 마이크를 해당 CABLE Output으로 설정하세요.", "Use the matching CABLE Output as your call app’s microphone.") :
                    target.Virtual ? L("통화 앱에서 연결된 가상 마이크를 선택하세요.", "Select the matching virtual microphone in your call app.") :
                    L("재생 장치로 듣는 중입니다. 통화 앱의 원본 마이크는 바뀌지 않습니다.", "Local playback only. The original microphone in other apps is unchanged.");
            }
            else if (error != null)
            {
                color = Ui.Color("Bad");
                label = L("오디오 연결 실패", "Audio connection failed");
                detail = error;
            }
            else
            {
                label = L("마스킹 대기 중", "Masking is off");
                if (Loop || Duplicate)
                {
                    detail = Loop ? L("같은 가상 케이블로 소리가 되돌아옵니다. 실제 마이크를 선택하세요.", "This cable would feed back. Choose a physical microphone.") :
                        L("출력과 모니터링은 다른 장치로 지정하세요.", "Choose different devices for output and monitoring.");
                    color = Ui.Color("Warning");
                }
                else if (input.SelectedIndex < 0)
                    detail = L("마이크를 연결해 선택하세요. 장치를 연결한 뒤 새로 고침을 누르세요.", "Select a microphone. Refresh after connecting a device.");
                else if (output.SelectedIndex < 0)
                    detail = L("처리음을 보낼 장치를 선택하세요. 통화 앱에는 가상 케이블이 필요합니다.", "Choose an output. A virtual cable is needed to route audio into a call app.");
                else if (options.MonitorOn && monitor.SelectedIndex < 0)
                    detail = L("모니터링할 헤드폰을 선택하세요.", "Choose headphones for monitoring.");
                else if (!target.Virtual)
                    detail = L("이 출력에서는 직접 들을 수 있습니다. 통화 앱 연결은 가이드를 확인하세요.", "This output plays audio locally. See the guide for use with a call app.");
                else detail = options.Quiet ? L("설정에서 감쇠 전용 모드가 켜져 있습니다.", "Attenuation only is enabled in Settings.") :
                    L("시작하면 선택한 마이크에서 타건음을 감지해 위장음을 섞습니다.", "Start to detect keystrokes and mix in decoy sounds.");
            }
            Text("StateLabel").Text = label;
            Text("StateDetail").Text = detail;
            Text("StateDetail").Foreground = error == null ? Ui.Color("Dim") : Ui.Color("Bad");
            C<System.Windows.Shapes.Ellipse>("StatusDot").Fill = color;
            input.IsEnabled = output.IsEnabled = monitorOn.IsEnabled = Button("Refresh").IsEnabled = !running;
            monitor.IsEnabled = !running && options.MonitorOn;
            volume.IsEnabled = options.MonitorOn;
            Button("Preview").IsEnabled = !running && renders.Length != 0;
            Button("Calibrate").IsEnabled = !running && (input.SelectedIndex >= 0 || options.ToneCode != 0);
            C<UniformGrid>("Profiles").IsEnabled = !options.Quiet;
            C<UniformGrid>("Profiles").Opacity = options.Quiet ? .5 : 1;
            power.IsEnabled = running || Ready;
            power.Background = running ? Ui.Hex("#462933") : Ui.Color("Accent");
            power.Foreground = running ? Ui.Hex("#FFAFB7") : Ui.Hex("#092620");
            string command = running ? L("처리 중지", "Stop audio") : L("마스킹 시작", "Start masking");
            Text("PowerLabel").Text = command;
            Text("PowerIcon").Text = running ? "\uE71A" : "\uE7E8";
            Button("CloseApp").ToolTip = options.TrayOnClose ? L("트레이로 숨기기 · 종료는 Ctrl+Q", "Hide to tray · Ctrl+Q to quit") : L("종료", "Quit");
            if (tray != null)
            {
                tray.Text = "KeyVeil · " + label;
                trayPower.Text = command;
            }
        }
        private void Toggle()
        {
            if (running) { Stop(); return; }
            if (child != null || !Ready) { Show(); return; }
            Start(false);
        }
        private bool Start(bool automatic)
        {
            if (!Ready || running) return false;
            if (automatic && !options.MayResume) return false;
            if (!automatic && (!Selected(output).StandardCableInput || Selected(input).Virtual || options.MonitorOn))
            {
                if (!testing) Show();
                string devices = Selected(output).Name + "\n" +
                    (options.MonitorOn ? Selected(monitor).Name + "\n" : "");
                if (!Confirm(L("재생 장치 확인", "Check playback devices"),
                    devices + "\n" + L("선택한 장치로 마이크 소리가 전송됩니다. 소리가 되돌아오는 경로를 피하고, 헤드폰을 쓰고 볼륨을 낮춰 주세요.",
                    "Your microphone will go to the devices above. Avoid feedback loops. Use headphones and lower the volume."),
                    L("시작", "Start"))) return false;
            }
            error = null;
            last = default(Stats);
            ticks = 0;
            int result = audio.Start(options);
            if (result != 0) { Fail(result); return false; }
            running = true;
            connected = false;
            ClearMeter(true);
            UpdateView();
            Modified();
            if (!testing) timer.Start();
            return true;
        }
        private void Stop()
        {
            timer.Stop();
            audio.Stop();
            running = connected = false;
            ClearMeter(false);
            UpdateView();
        }
        private void ClearMeter(bool resetCounts)
        {
            inLevel.Display(0, true);
            outLevel.Display(0, true);
            Text("Timing").Text = "dBFS";
            if (resetCounts) Text("Detected").Text = Text("Decoys").Text = "0";
        }
        internal void Poll()
        {
            if (!running) return;
            last = audio.Poll();
            if (last.State == 3 || last.State == 0) { Fail(last.Error); return; }
            if (last.State != 2) return;
            if (!connected)
            {
                connected = true;
                UpdateView();
                if (!Window.IsVisible && tray != null)
                    tray.ShowBalloonTip(2200, "KeyVeil", L("선택한 마이크로 처리를 시작했습니다.", "Processing started on your selected mic."), Forms.ToolTipIcon.Info);
            }
            if (!testing && (!Window.IsVisible || Window.WindowState == WindowState.Minimized))
            {
                timer.Interval = TimeSpan.FromMilliseconds(400);
                return;
            }
            if (!testing && timer.Interval.TotalMilliseconds != 60) timer.Interval = TimeSpan.FromMilliseconds(60);
            inLevel.Display(last.InputPeak);
            outLevel.Display(last.OutputPeak);
            Text("Detected").Text = ShortNumber(last.Detections);
            Text("Decoys").Text = ShortNumber(last.Decoys);
            if (ticks++ % 8 == 0)
            {
                string delay = last.LatencyMs > 0 ? "  ·  ≈ " + last.LatencyMs + " ms" : "";
                Text("Timing").Text = (last.SampleRate / 1000.0).ToString("0.##") + " kHz" + delay + "  ·  dBFS";
                Text("Timing").ToolTip = L("로컬 출력까지의 추정치입니다. 외부 앱과 장치 자체 지연은 제외됩니다.", "Estimated local delay. Excludes physical hardware and downstream apps.");
            }
        }
        private static string ShortNumber(ulong n)
        {
            return n < 100000 ? n.ToString("N0") : n < 1000000 ? (n / 1000) + "k" : (n / 1000000d).ToString("0.#") + "M";
        }
        private void Fail(int result)
        {
            error = Failure(result);
            Stop();
            if (tray != null && !Window.IsVisible)
            {
                tray.ShowBalloonTip(6000, "KeyVeil", error, Forms.ToolTipIcon.Error);
                Show();
            }
        }
        private string Failure(int result)
        {
            string advice;
            switch (unchecked((uint)result))
            {
                case 0x80070005:
                    advice = L("Windows 개인 정보 설정에서 데스크톱 앱의 마이크 액세스를 허용하세요.", "Allow desktop microphone access in Windows privacy settings."); break;
                case 0x88890008:
                    advice = L("지원하지 않는 형식입니다. 장치의 기본 형식을 48 kHz로 바꿔 보세요.", "Unsupported audio format. Try setting the device to 48 kHz."); break;
                case 0x8889000A:
                case 0x800700AA:
                    advice = L("장치가 사용 중입니다. 잠시 후 다시 시도하세요.", "The device is busy. Try again shortly."); break;
                case 0x800705B4:
                    advice = L("장치가 응답하지 않습니다. 연결 상태를 확인하세요.", "The device stopped responding. Check its connection."); break;
                default:
                    advice = L("장치 연결을 확인하고 새로 고침 후 다시 시도하세요.", "Check the devices, refresh and try again."); break;
            }
            return advice + (result == 0 ? "" : "  (0x" + result.ToString("X8") + ")");
        }
    }
}
