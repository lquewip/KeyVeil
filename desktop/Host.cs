// SPDX-License-Identifier: MIT
using System;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Threading;
using Forms = System.Windows.Forms;

[assembly: AssemblyTitle("KeyVeil")]
[assembly: AssemblyProduct("KeyVeil")]
[assembly: AssemblyDescription("Local keyboard sound masking for microphone audio")]
[assembly: AssemblyVersion("0.1.0.0")]
[assembly: AssemblyFileVersion("0.1.0.3")]
[assembly: AssemblyInformationalVersion("0.1.0-beta.3")]

namespace KeyVeil
{
    internal static class Ui
    {
        public static void Initialize()
        {
            var theme = (ResourceDictionary)Load("Theme", false);
            Application.Current.Resources.MergedDictionaries.Add(theme);
            ToolTipService.ShowDurationProperty.OverrideMetadata(typeof(FrameworkElement), new FrameworkPropertyMetadata(18000));
        }
        // All markup is embedded in this assembly. No paths or runtime device
        // strings are interpreted as XAML.
        public static object Load(string name, bool korean)
        {
            using (var file = Assembly.GetExecutingAssembly().GetManifestResourceStream(name + ".xaml"))
            using (var reader = new StreamReader(file, Encoding.UTF8))
            {
                string source = reader.ReadToEnd();
                string translated = Regex.Replace(source, "«([^|»]*)\\|([^»]*)»", m => m.Groups[korean ? 1 : 2].Value);
                return XamlReader.Parse(translated);
            }
        }
        public static Brush Color(string key) { return (Brush)Application.Current.FindResource(key); }
        public static SolidColorBrush Hex(string value)
        {
            var brush = new SolidColorBrush((Color)ColorConverter.ConvertFromString(value));
            brush.Freeze();
            return brush;
        }
        public static T Get<T>(this FrameworkElement win, string name) where T : FrameworkElement
        {
            var control = win.FindName(name) as T;
            if (control == null) throw new InvalidOperationException("Missing control " + name);
            return control;
        }
        public static void Fit(Window window)
        {
            Rect work = SystemParameters.WorkArea;
            if (window.Width > work.Width) window.Width = window.MinWidth = Math.Max(320, work.Width);
            if (window.Height > work.Height)
            {
                window.MinHeight = Math.Min(window.MinHeight, work.Height);
                window.Height = Math.Max(320, work.Height);
            }
        }
    }

    internal static class Host
    {
        [STAThread]
        private static int Main(string[] args)
        {
            try
            {
                bool first;
                using (var single = new Mutex(true, @"Local\KeyVeil.Desktop.01", out first))
                using (var activate = new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\KeyVeil.Show.01"))
                {
                    if (!first)
                    {
                        activate.Set();
                        return 0;
                    }
                    var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
                    Ui.Initialize();
                    using (var main = new MainView(new Wasapi(), Options.Read(Options.FilePath), false))
                    {
                        var wake = ThreadPool.RegisterWaitForSingleObject(activate, (state, timeout) =>
                            app.Dispatcher.BeginInvoke(new Action(main.Show)), null, Timeout.Infinite, false);
                        try
                        {
                            app.SessionEnding += (s, e) => main.Shutdown();
                            main.Launch(args.Length == 1 && args[0] == "--background");
                            return app.Run();
                        }
                        finally { wake.Unregister(null); }
                    }
                }
            }
            catch (Exception ex)
            {
                bool ko = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ko";
                string reason = ex is DllNotFoundException || ex is EntryPointNotFoundException || ex is BadImageFormatException
                    ? (ko ? "KeyVeil.Audio.dll을 불러올 수 없습니다. ZIP을 새 폴더에 모두 풀고 다시 실행하세요." :
                            "KeyVeil.Audio.dll could not load. Extract the entire ZIP to a new folder, then try again.")
                    : (ko ? "KeyVeil을 실행할 수 없습니다. " : "Could not run KeyVeil. ") + ex.GetType().Name + " 0x" + ex.HResult.ToString("X8");
                MessageBox.Show(reason, "KeyVeil", MessageBoxButton.OK, MessageBoxImage.Error);
                return 1;
            }
        }
    }

    internal sealed class Level
    {
        private readonly Border[] blocks = new Border[55];
        private readonly TextBlock label;
        private readonly Brush lit, dark = Ui.Hex("#303745"), warn = Ui.Color("Warning"), hot = Ui.Color("Bad");
        private double smooth = -70;
        private int count;
        public Level(Grid parent, TextBlock text, Brush color)
        {
            label = text;
            lit = color;
            for (int i = 0; i < blocks.Length; ++i)
            {
                parent.ColumnDefinitions.Add(new ColumnDefinition());
                var tile = new Border { Background = dark, CornerRadius = new CornerRadius(1.5), Margin = new Thickness(0, 0, 2, 0) };
                Grid.SetColumn(tile, i);
                parent.Children.Add(tile);
                blocks[i] = tile;
            }
        }
        public void Display(float peak, bool reset = false)
        {
            double db = peak > 0 && !float.IsInfinity(peak) ? 20 * Math.Log10(peak) : -70;
            smooth = reset ? -70 : Math.Max(db, smooth - 2.8);
            int next = Math.Max(0, Math.Min(blocks.Length, (int)Math.Ceiling((smooth + 60) * blocks.Length / 60)));
            for (int i = Math.Min(count, next); i < Math.Max(count, next); ++i)
                blocks[i].Background = i >= next ? dark : (i > 52 ? hot : (i > 46 ? warn : lit));
            count = next;
            string value = smooth <= -60 ? "−∞" : smooth.ToString("0.0", CultureInfo.InvariantCulture);
            if (label.Text != value) label.Text = value;
        }
    }
}
