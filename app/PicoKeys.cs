using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Security.Principal;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Shapes;
using Microsoft.Win32;
using Forms = System.Windows.Forms;

[assembly: AssemblyTitle("PicoKeys")]
[assembly: AssemblyDescription("Windows-Begleiter für den Pico 2")]
[assembly: AssemblyVersion("1.0.0.0")]

namespace PicoKeys
{
    internal sealed class Companion
    {
        const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
        const string RunName = "PicoKeys";
        static readonly string StartupCommand = "\"" + Assembly.GetExecutingAssembly().Location + "\" --tray";
        readonly Window window;
        readonly CheckBox startup;
        readonly PicoInput input;
        readonly bool listening;
        bool quitting;

        [STAThread]
        static void Main(string[] args)
        {
            bool background = args.Length == 1 && args[0] == "--tray";
            bool first;
            string name = @"Local\PicoKeys.Open." + WindowsIdentity.GetCurrent().User.Value;
            using (var signal = new EventWaitHandle(false, EventResetMode.AutoReset, name, out first))
            {
                if (!first)
                {
                    if (!background) signal.Set();
                    return;
                }

                Run(new Application(), signal, background);
            }
        }

        internal static void Run(Application app, EventWaitHandle signal, bool background)
        {
            Forms.Application.EnableVisualStyles();
            var companion = new Companion();
            app.MainWindow = companion.window;
            app.ShutdownMode = ShutdownMode.OnMainWindowClose;
            app.SessionEnding += delegate { companion.quitting = true; };
            using (var icon = System.Drawing.Icon.ExtractAssociatedIcon(Assembly.GetExecutingAssembly().Location))
            using (var menu = new Forms.ContextMenuStrip())
            using (var tray = new Forms.NotifyIcon { Icon = icon, Text = "PicoKeys", ContextMenuStrip = menu })
            {
                menu.Items.Add("PicoKeys öffnen", null, delegate { companion.Show(); });
                menu.Items.Add("Beenden", null, delegate { companion.Quit(); });
                tray.MouseClick += delegate(object sender, Forms.MouseEventArgs e) {
                    if (e.Button == Forms.MouseButtons.Left) companion.Show();
                };
                tray.Visible = true;
                var wait = ThreadPool.RegisterWaitForSingleObject(signal, delegate {
                    app.Dispatcher.BeginInvoke(new Action(companion.Show));
                }, null, Timeout.Infinite, false);
                if (!background) companion.Show();
                app.Run();
                wait.Unregister(null);
            }
        }

        static Window CreateWindow()
        {
            // Embedded at build time. Never load UI markup or commands from the device.
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("PicoKeys.xaml"))
                return (Window)XamlReader.Load(stream);
        }

        Companion()
        {
            window = CreateWindow();
            window.MaxHeight = SystemParameters.WorkArea.Height;
            window.MaxWidth = SystemParameters.WorkArea.Width;
            window.Closing += delegate(object sender, System.ComponentModel.CancelEventArgs e) {
                if (quitting) return;
                e.Cancel = true;
                window.Hide();
            };
            Button("Quit").Click += delegate { Quit(); };
            startup = (CheckBox)window.FindName("Startup");
            ReadStartup();
            startup.Click += delegate { ChangeStartup(); };

            Link("Settings", "ms-settings:signinoptions");
            Link("Google", "https://myaccount.google.com/signinoptions/passkeys");
            Link("Microsoft", "https://account.live.com/proofs/manage");
            Link("GitHub", "https://github.com/settings/security");
            Button("LocalTest").Click += delegate { OpenWebTest(); };
            input = new PicoInput(Show, Refresh);
            listening = input.Start(new WindowInteropHelper(window).EnsureHandle());
            Refresh();
        }

        Button Button(string name) { return (Button)window.FindName(name); }

        void OpenWebTest()
        {
            string directory = System.IO.Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "webtest");
            string starter = System.IO.Path.Combine(directory, "Start.cmd");
            if (!File.Exists(starter))
            {
                MessageBox.Show(window,
                    "Der lokale Browser-Test fehlt. Entpacke den Ordner „webtest“ neben PicoKeys.exe.",
                    "PicoKeys", MessageBoxButton.OK, MessageBoxImage.Information);
                return;
            }
            Launch(new ProcessStartInfo(starter) { UseShellExecute = true, WorkingDirectory = directory });
        }

        void Link(string name, string uri)
        {
            var button = Button(name);
            button.ToolTip = uri;
            button.Click += delegate { Launch(new ProcessStartInfo(uri) { UseShellExecute = true }); };
        }

        void Launch(ProcessStartInfo target)
        {
            try
            {
                using (Process.Start(target)) { }
            }
            catch (Exception ex)
            {
                MessageBox.Show(window, "Öffnen fehlgeschlagen.\n" + ex.Message,
                    "PicoKeys", MessageBoxButton.OK, MessageBoxImage.Warning);
            }
        }

        void ReadStartup()
        {
            try
            {
                using (var key = Registry.CurrentUser.OpenSubKey(RunKey))
                    startup.IsChecked = key != null && Equals(key.GetValue(RunName), StartupCommand);
            }
            catch (Exception ex)
            {
                startup.IsEnabled = false;
                startup.ToolTip = ex.Message;
            }
        }

        // Only a user click may create or delete our own per-user startup value.
        void ChangeStartup()
        {
            try
            {
                if (StartupCommand.Length > 260) throw new IOException("Der Dateipfad ist zu lang.");
                using (var key = Registry.CurrentUser.CreateSubKey(RunKey))
                {
                    object current = key.GetValue(RunName);
                    if (current != null && !Equals(current, StartupCommand))
                        throw new IOException("Für PicoKeys gibt es bereits einen anderen Autostart-Eintrag.");
                    if (startup.IsChecked == true) key.SetValue(RunName, StartupCommand, RegistryValueKind.String);
                    else key.DeleteValue(RunName, false);
                }
            }
            catch (Exception ex)
            {
                ReadStartup();
                MessageBox.Show(window, "Der Autostart konnte nicht geändert werden.\n" + ex.Message,
                    "PicoKeys", MessageBoxButton.OK, MessageBoxImage.Warning);
            }
        }

        void Refresh()
        {
            bool connected = listening && PicoInput.Connected();
            var status = (TextBlock)window.FindName("Status");
            status.Text = !listening ? "USB-Taste nicht verfügbar" :
                connected ? "Über USB verbunden" : "Kein PicoKey erkannt";
            ((Ellipse)window.FindName("Light")).Fill = new SolidColorBrush(connected
                ? Color.FromRgb(96, 235, 190) : Color.FromRgb(255, 195, 106));
            ((TextBlock)window.FindName("Hint")).Text = !listening ? "Bitte starte PicoKeys erneut." :
                connected ? "BOOTSEL öffnet die App im Leerlauf." : "Schließe den Pico 2 mit PicoKeys-Firmware an.";
        }

        void Show()
        {
            if (quitting) return;
            Refresh();
            if (!window.IsVisible) window.Show();
            if (window.WindowState == WindowState.Minimized) window.WindowState = WindowState.Normal;
            window.Activate();
        }

        void Quit()
        {
            quitting = true;
            window.Close();
        }
    }
}
