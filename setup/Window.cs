// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Diagnostics;
using System.IO;
using System.ComponentModel;
using System.Reflection;
using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Microsoft.Win32;
using Result = Plugin.Result;

[assembly: AssemblyTitle("KeyVeil OBS Setup")]
[assembly: AssemblyProduct("KeyVeil")]
[assembly: AssemblyVersion("0.1.0.0")]
[assembly: AssemblyFileVersion("0.1.0.3")]
[assembly: AssemblyInformationalVersion("0.1.0-beta.3")]

internal sealed partial class Setup : Window
{
    static Brush ColorOf(string value) => (Brush)new BrushConverter().ConvertFromString(value);
    static readonly Brush Mint = ColorOf("#5AE6C0"), Ink = ColorOf("#101319"), Muted = ColorOf("#B8C1D1"),
        PanelColor = ColorOf("#1A1E26"), Amber = ColorOf("#FFCA84");
    bool korean = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ko";
    string T(string ko, string en) => korean ? ko : en;
#if SETUP_TEST
    readonly Version obs = null;
#else
    readonly Version obs = Detect();
#endif
    bool modern;
#if SETUP_TEST
    // Conventional display path for the isolated setup screenshots. All
    // filesystem operations in tests target a separate scratch directory.
    readonly string root = @"C:\ProgramData";
#else
    readonly string root = new Plugin().Root;
#endif
    readonly StackPanel body = new StackPanel { Margin = new Thickness(28,24,28,26) };

    static Version Detect()
    {
        foreach (var view in new[] { RegistryView.Registry64, RegistryView.Registry32, RegistryView.Default })
        {
            try
            {
                string dir;
                if (view == RegistryView.Default)
                    dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "obs-studio");
                else using (var hive = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, view))
                using (var key = hive.OpenSubKey(@"SOFTWARE\OBS Studio"))
                    dir = key?.GetValue(null) as string;
                if (string.IsNullOrEmpty(dir) || Path.GetPathRoot(dir).Length != 3 ||
                    new DriveInfo(Path.GetPathRoot(dir)).DriveType != DriveType.Fixed) continue;
                var exe = Path.Combine(dir, @"bin\64bit\obs64.exe");
                if (!File.Exists(exe)) continue;
                var info = FileVersionInfo.GetVersionInfo(exe);
                if (info.FileMajorPart > 0) return new Version(info.FileMajorPart,info.FileMinorPart,info.FileBuildPart);
            }
            catch (Exception) { /* Detection only provides a default selection. */ }
        }
        return null;
    }

    static bool Running()
    {
        bool found = false;
        foreach (string name in new[] {"obs64","obs32"})
            foreach (var process in Process.GetProcessesByName(name))
            {
                found = true;
                process.Dispose();
            }
        return found;
    }

    static TextBlock Label(string text, double size = 14, Brush color = null, double top = 0) =>
        new TextBlock { Text = text, FontSize = size, Foreground = color ?? Muted,
            TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0,top,0,0), VerticalAlignment = VerticalAlignment.Center };
    static Button ActionButton(string text, Action click, bool primary = false)
    {
        var button = new Button { Content = text, Background = primary ? Mint : ColorOf("#303744"),
            Foreground = primary ? Ink : Brushes.White, BorderThickness = new Thickness(0),
            FontWeight = FontWeights.SemiBold, Padding = new Thickness(18,9,18,9), MinWidth = 90 };
        button.Click += (s,e) => click();
        return button;
    }
#if SETUP_TEST
    bool Exists(bool layout) => false;
#else
    bool Exists(bool layout) => File.Exists(Path.Combine(root,Plugin.Relative(layout)));
#endif
    string Target => Path.Combine(root,Plugin.Relative(modern));
    bool Unsupported => obs != null && obs < Plugin.Minimum;

    Setup()
    {
        Title = "KeyVeil   /   OBS Studio";
        Background = Ink;
        FontFamily = new FontFamily("Segoe UI, Malgun Gothic");
        FontSize = 14;
        Width = 548;
        MaxWidth = SystemParameters.WorkArea.Width;
        MaxHeight = SystemParameters.WorkArea.Height;
        ResizeMode = ResizeMode.CanMinimize;
        SizeToContent = SizeToContent.Height;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        Content = new ScrollViewer { Content = body, VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        modern = Plugin.Modern(obs) || (obs == null && !Exists(false));
        Render();
    }

    void Render()
    {
        body.Children.Clear();
        var card = new StackPanel { Margin = new Thickness(18,14,18,18) };
        var head = new DockPanel();
        var language = ActionButton(T("English","한국어"), () => { korean = !korean; Render(); });
        DockPanel.SetDock(language,Dock.Right);
        head.Children.Add(language);
        var brand = Label("KeyVeil    /    OBS Studio",18,Mint);
        brand.FontWeight = FontWeights.SemiBold;
        head.Children.Add(brand);
        body.Children.Add(head);
        var title = Label(T("마이크 보호 필터 설치","Microphone filter setup"),26,Brushes.White,21);
        title.FontWeight = FontWeights.SemiBold;
        body.Children.Add(title);
        body.Children.Add(Label("0.1.0-beta.3    ·    Windows x64    ·    " + T("모든 사용자","All users"),14,Muted,4));
        body.Children.Add(new Border { Background = PanelColor, CornerRadius = new CornerRadius(8), Child = card, Margin = new Thickness(0,20,0,0) });
        card.Children.Add(Label(obs == null ? T("OBS를 찾지 못했습니다. 사용할 버전을 선택하세요.","OBS was not detected. Select your OBS version.") :
            "OBS Studio " + obs + (Unsupported ? T("  ·  30.2.3 이상이 필요합니다.","  ·  Requires 30.2.3 or newer.") : T(" 감지됨"," detected")),15,Unsupported ? Amber : Brushes.White));
        var versions = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0,14,0,14) };
        foreach (bool layout in new[] {false,true})
        {
            var option = new RadioButton { Content = layout ? "OBS 33+" : "OBS 30.2.3 – 32.x", IsChecked = layout == modern,
                Foreground = Brushes.White, Padding = new Thickness(5,0,0,0), Margin = new Thickness(0,0,22,0) };
            option.Checked += (s,e) => { modern = layout; Render(); };
            versions.Children.Add(option);
        }
        card.Children.Add(versions);
        card.Children.Add(Label(Target,13));
        bool other = Exists(!modern), current = Exists(modern);
        if (other)
            card.Children.Add(Label(current ? T("두 경로 모두 DLL이 있습니다. 제거는 선택한 경로에만 적용됩니다.","Both layouts contain a DLL. Removal affects only the selected path.") :
                T("다른 버전 경로에 DLL이 있습니다. 해당 경로를 선택해 먼저 제거하세요.","Select the other layout and remove its DLL before switching versions."),14,Amber,12));
        else if (current) card.Children.Add(Label(T("DLL이 있습니다. 작업 전에 파일 일치 여부를 확인합니다.","DLL found. Setup will verify its contents before proceeding."),14,Mint,12));
        else if (!Unsupported && obs != null && Plugin.Modern(obs) != modern)
            card.Children.Add(Label(T("감지된 OBS와 다른 경로입니다. 제거할 때만 사용하세요.","This layout differs from the detected version. Removal only."),14,Amber,12));
        body.Children.Add(Label(T("OBS를 종료하세요. 포터블 버전은 안내서에 따라 수동 설치하세요.",
            "Exit OBS first. See the guide for portable installations."),14,Muted,17));
        var actions = new DockPanel { Margin = new Thickness(0,21,0,0), LastChildFill = false };
        var install = ActionButton(T("필터 설치","Install filter"), () => Apply(false), true);
        install.IsEnabled = !other && !Unsupported && (obs == null || Plugin.Modern(obs) == modern);
        DockPanel.SetDock(install,Dock.Right);
        actions.Children.Add(install);
        actions.Children.Add(ActionButton(T("필터 제거","Remove filter"), () => Apply(true)));
        body.Children.Add(actions);
    }
    void Report(string text, bool warn = false) =>
        MessageBox.Show(this,text,Title,MessageBoxButton.OK,warn ? MessageBoxImage.Warning : MessageBoxImage.Information);

#if SETUP_TEST
    void Apply(bool remove) { throw new InvalidOperationException(); }
#else
    void Apply(bool remove)
    {
        var question = remove ? T("이 경로에서 동일한 필터 파일만 제거할까요?","Remove the matching filter file from this location?") :
            T("모든 사용자를 위해 이 경로에 필터를 설치할까요?","Install the filter here for all users?");
        if (MessageBox.Show(this,question + "\n\n" + Target,Title,MessageBoxButton.YesNo,MessageBoxImage.Question,MessageBoxResult.No) != MessageBoxResult.Yes) return;
        try
        {
            if (Running()) { Report(T("OBS를 완전히 종료한 후 다시 시도하세요.","Exit OBS completely and try again."),true); return; }
            if (!remove && Exists(!modern)) { Render(); return; }
            Result result;
            using (var plugin = new Plugin()) result = plugin.Apply(modern,remove);
            Render();
            switch (result)
            {
                case Result.OtherLayout:
                    Report(T("다른 경로의 DLL을 먼저 제거하세요.","Remove the DLL in the other layout first."),true); break;
                case Result.Conflict:
                    Report(T("다른 DLL이 있어 변경하지 않았습니다. 이전 버전의 설치 프로그램으로 먼저 제거하세요.",
                        "A different DLL was left untouched. Use its original setup program to remove it before upgrading."),true); break;
                case Result.Missing: Report(T("선택한 경로에 필터가 없습니다.","No filter was found at the selected path.")); break;
                case Result.Removed: Report(T("선택한 필터 파일을 제거했습니다.","The selected filter file was removed.")); break;
                default:
                    Report((result == Result.Installed ? T("설치했습니다.","Installed.") : T("이미 설치되어 있습니다.","Already installed.")) +
                        T("\n\nOBS에서 마이크의 필터 → + → KeyVeil을 선택하세요.","\n\nIn OBS, open Filters for your microphone, then choose + → KeyVeil.")); break;
            }
        }
        catch (InvalidDataException) { Report(T("연결된 파일 또는 안전하지 않은 경로입니다. 설치 경로를 확인하세요.","Linked file or unsafe path. Check the installation folders."),true); }
        catch (Exception ex)
        {
            var denied = ex is UnauthorizedAccessException || (ex as Win32Exception)?.NativeErrorCode == 5;
            Report((denied ? T("접근이 거부되었습니다. 읽기 전용 설정을 확인하거나 관리자에게 설치를 요청하세요.",
                "Access denied. Check read-only settings or ask an administrator to run setup.") :
                T("OBS를 종료하고 경로 및 권한을 확인하세요.","Close OBS and check the path and permissions.")) + "\n\n" + ex.Message,true);
        }
    }
#endif
    [STAThread]
    static void Main() { new Application().Run(new Setup()); }
}
