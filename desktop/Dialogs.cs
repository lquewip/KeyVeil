// SPDX-License-Identifier: MIT
using System;
using System.Diagnostics;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

namespace KeyVeil
{
    internal sealed partial class MainView
    {
        internal Window Dialog(string section, string title, string primary)
        {
            var dialog = (Window)Ui.Load("Dialog", ko);
            if (!testing) dialog.Owner = Window;
            dialog.Title = title + " · KeyVeil";
            dialog.Get<TextBlock>("TitleLabel").Text = title;
            dialog.Get<Button>("Action").Content = primary;
            dialog.Get<Button>("Dismiss").Click += (s, e) => dialog.Close();
            dialog.Get<Button>("CancelAction").Click += (s, e) => dialog.Close();
            dialog.PreviewKeyDown += (s, e) => { if (e.Key == Key.Escape) dialog.Close(); };
            dialog.Get<StackPanel>(section + "Panel").Visibility = Visibility.Visible;
            dialog.Get<ScrollViewer>("Details").MaxHeight = Math.Min(510, Math.Max(160, SystemParameters.WorkArea.Height - 162));
            return dialog;
        }
        private void Ask(Window dialog)
        {
            if (child != null || quitting) return;
            child = dialog;
            try { present(dialog); }
            finally { child = null; }
        }
        private bool Confirm(string title, string text, string primary)
        {
            var dialog = Dialog("Notice", title, primary);
            dialog.Get<TextBlock>("Notice").Text = text;
            bool accepted = false;
            dialog.Get<Button>("Action").Click += (s, e) => { accepted = true; dialog.Close(); };
            Ask(dialog);
            return accepted;
        }
        private void Guide()
        {
            var dialog = Dialog("Guide", L("연결 가이드", "Setup guide"), L("닫기", "Close"));
            dialog.Get<Button>("CancelAction").Visibility = Visibility.Collapsed;
            dialog.Get<Button>("Action").Click += (s, e) => dialog.Close();
            dialog.Get<Button>("CableLink").Click += (s, e) =>
            {
                try { Process.Start(new ProcessStartInfo("https://vb-audio.com/Cable/") { UseShellExecute = true }); }
                catch (Exception) { MessageBox.Show(dialog, "https://vb-audio.com/Cable/", "VB-CABLE"); }
            };
            Ask(dialog);
        }
        private void Preferences()
        {
            var dialog = Dialog("Preferences", L("설정", "Settings"), L("저장", "Save"));
            var startup = dialog.Get<CheckBox>("AutoStart");
            var toTray = dialog.Get<CheckBox>("TrayOnClose");
            var language = dialog.Get<CheckBox>("Korean");
            var quiet = dialog.Get<CheckBox>("Quiet");
            var guard = dialog.Get<CheckBox>("Guard");
            bool wasAuto = !testing && SignIn.Registered();
            startup.IsChecked = wasAuto;
            startup.IsEnabled = wasAuto || connected;
            toTray.IsChecked = options.TrayOnClose;
            language.IsChecked = options.Korean;
            quiet.IsChecked = options.Quiet;
            guard.IsChecked = options.Guard;
            guard.IsEnabled = !options.Quiet;
            quiet.Checked += (s, e) => guard.IsEnabled = false;
            quiet.Unchecked += (s, e) => guard.IsEnabled = true;
            var line = dialog.Get<TextBlock>("Diagnostics");
            line.Text = L("오디오 엔진 지연 6 ms  ·  버퍼 부족 ", "DSP delay 6 ms  ·  FIFO underruns ") +
                last.Underruns + L("  ·  입력 끊김 및 버퍼 초과 ", "  ·  Discontinuities and overflows ") + last.Overruns;
            if (wasAuto && (!SignIn.Enabled() || !options.MayResume))
            {
                line.Foreground = Ui.Color("Warning");
                line.Text = L("이전 위치나 다른 장치의 로그인 설정이 남아 있습니다. 먼저 로그인 시작을 끄고 저장한 뒤 다시 설정하세요.",
                    "An earlier copy or route is registered at sign-in. Turn off the sign-in option and save before enabling it here.");
            }
            dialog.Get<Button>("Action").Click += (s, e) =>
            {
                bool enable = startup.IsChecked == true;
                if (enable && !wasAuto && (!connected || !Ready))
                {
                    line.Text = L("오디오가 중지되었습니다. 다시 시작하고 설정하세요.", "Audio is stopped. Start it before enabling this option.");
                    line.Foreground = Ui.Color("Bad");
                    return;
                }
                if (!testing && wasAuto != enable)
                {
                    string prior = options.AutoRoute;
                    options.AutoRoute = enable ? options.RouteFingerprint() : "";
                    if (!options.Save(Options.FilePath) || !SignIn.Set(enable))
                    {
                        options.AutoRoute = prior;
                        options.Save(Options.FilePath);
                        line.Text = L("로그인 설정을 변경할 수 없습니다. 폴더와 계정 권한을 확인하세요.", "Could not update sign-in settings. Check your permissions.");
                        line.Foreground = Ui.Color("Bad");
                        return;
                    }
                }
                options.TrayOnClose = toTray.IsChecked == true;
                options.Quiet = quiet.IsChecked == true;
                options.Guard = guard.IsChecked == true;
                options.Korean = language.IsChecked == true;
                if (running) audio.Update(options);
                Modified();
                UpdateView();
                dialog.Close();
            };
            Ask(dialog);
        }

        // Preview and calibration are mutually exclusive with live routing.
        // Only aggregate measurements cross the native boundary.
        private void SampleDialog(bool calibrate)
        {
            if (running || child != null) return;
            string primary = calibrate ? L("8초 측정 시작", "Start 8 s check") : L("재생", "Play");
            var dialog = Dialog(calibrate ? "Calibrate" : "Preview",
                calibrate ? L("내 키보드에 맞추기", "Match my keyboard") : L("효과 미리듣기", "Preview the effect"), primary);
            var action = dialog.Get<Button>("Action");
            var cancel = dialog.Get<Button>("CancelAction");
            var forget = dialog.Get<Button>("Forget");
            var target = dialog.Get<ComboBox>("PreviewOutput");
            var gain = dialog.Get<Slider>("PreviewVolume");
            var gainText = dialog.Get<TextBlock>("PreviewLevel");
            var tone = dialog.Get<TextBlock>("ToneLabel");
            var progress = dialog.Get<StackPanel>("ProgressPanel");
            var bar = (ScaleTransform)dialog.Get<Border>("Bar").RenderTransform;
            var info = dialog.Get<TextBlock>("ProgressLabel");
            var poll = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(80) };
            var previewOptions = options.Copy();
            bool active = false;
            uint pending = 0;
            if (calibrate)
            {
                dialog.Get<TextBlock>("CalibrationMic").Text = Selected(input).Name ?? L("마이크를 먼저 선택하세요.", "Select a microphone first.");
                tone.Text = options.ToneCode != 0 ? L("현재 OBS 음색 코드  ", "Current OBS timbre code  ") + options.ToneCode :
                    L("아직 측정한 음색이 없습니다.", "No custom timbre yet.");
                forget.Visibility = options.ToneCode != 0 ? Visibility.Visible : Visibility.Collapsed;
                action.IsEnabled = input.SelectedIndex >= 0;
                forget.Click += (s, e) =>
                {
                    options.ToneCode = 0;
                    options.Custom = false;
                    UpdateTone();
                    Modified();
                    dialog.Close();
                };
            }
            else
            {
                // Never use a virtual call endpoint as the implicit preview target.
                var local = renders.Where(d => !d.Virtual).ToArray();
                Fill(target, local, options.MonitorOn ? options.Monitor : options.Output);
                if (local.Length == 0)
                    target.Tag = L("로컬 재생 장치가 없습니다", "No local playback devices");
                action.IsEnabled = target.SelectedIndex >= 0;
                target.SelectionChanged += (s, e) =>
                {
                    action.IsEnabled = target.SelectedIndex >= 0;
                    target.ToolTip = Selected(target).Name;
                };
                gain.Value = Math.Min(25, options.Volume);
                previewOptions.Volume = (int)gain.Value;
                gainText.Text = gain.Value + "%";
                gain.ValueChanged += (s, e) =>
                {
                    previewOptions.Volume = (int)gain.Value;
                    gainText.Text = previewOptions.Volume + "%";
                    if (active) audio.Update(previewOptions);
                };
            }
            Action end = () =>
            {
                poll.Stop();
                if (!active) return;
                audio.Stop();
                active = false;
                target.IsEnabled = gain.IsEnabled = forget.IsEnabled = true;
                action.IsEnabled = true;
                cancel.Content = L("닫기", "Close");
                action.Content = primary;
            };
            dialog.Closed += (s, e) => end();
            poll.Tick += (s, e) =>
            {
                if (!active) return;
                var stats = audio.Poll();
                uint duration = calibrate ? 8000u : 6000u;
                uint elapsed = Math.Min(duration, stats.ElapsedMs);
                bar.ScaleX = (double)elapsed / duration;
                if (stats.State == 1) return;
                if (stats.State == 2)
                {
                    string stage = calibrate ? L("측정 중  ·  타건 추정 ", "Measuring  ·  Detected ") + stats.CalibrationHits :
                        elapsed < 3000 ? L("원본 타건음", "Original taps") : L("설정 적용 후", "With your settings");
                    info.Text = stage + "   " + (elapsed / 1000.0).ToString("0.0") + " / " + (duration / 1000) + " s";
                    return;
                }
                end();
                if (stats.State == 3)
                {
                    info.Foreground = Ui.Color("Bad");
                    info.Text = Failure(stats.Error);
                    return;
                }
                bar.ScaleX = 1;
                if (!calibrate)
                {
                    info.Text = L("미리듣기를 마쳤습니다.", "Preview finished.");
                    action.Content = L("다시 재생", "Replay");
                }
                else if (Options.IsTone(stats.ToneCode))
                {
                    pending = stats.ToneCode;
                    tone.Text = L("새 OBS 음색 코드  ", "New OBS timbre code  ") + pending;
                    info.Text = L("타격 ", "Detected ") + stats.CalibrationHits +
                        L("회를 바탕으로 측정했습니다. 적용하면 기존 음색을 대체합니다.", " taps. Apply to replace any previous timbre.");
                    action.Content = L("적용", "Apply");
                    forget.IsEnabled = false;
                }
                else
                {
                    info.Text = L("충분한 타건음을 감지하지 못했습니다. 마이크를 가까이 두고 다시 시도하세요.", "Too few clear taps. Move the mic closer and try again.");
                    info.Foreground = Ui.Color("Warning");
                    action.Content = L("다시 측정", "Try again");
                }
            };
            action.Click += (s, e) =>
            {
                if (active) return;
                if (calibrate && pending != 0)
                {
                    options.ToneCode = pending;
                    options.Custom = true;
                    UpdateTone();
                    Modified();
                    dialog.Close();
                    return;
                }
                bar.ScaleX = 0;
                progress.Visibility = Visibility.Visible;
                info.Foreground = Ui.Color("Accent");
                info.Text = L("장치 연결 중…", "Connecting…");
                int result = calibrate ? audio.Calibrate(options.Input) : audio.Preview(Selected(target).Id, previewOptions);
                if (result != 0)
                {
                    info.Text = Failure(result);
                    info.Foreground = Ui.Color("Bad");
                    return;
                }
                active = true;
                target.IsEnabled = forget.IsEnabled = false;
                action.IsEnabled = false;
                cancel.Content = L("중지", "Stop");
                poll.Start();
            };
            Ask(dialog);
        }
    }
}
