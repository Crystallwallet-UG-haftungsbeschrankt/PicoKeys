using System;
using System.IO;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace PicoKeys
{
    internal static class Tests
    {
        static void Assert(bool value, string message)
        {
            if (!value) throw new InvalidOperationException(message);
        }

        [STAThread]
        static void Main()
        {
            var message = new byte[] { 0, 80, 75, 50, 1, 0, 0, 0, 0 };
            Assert(PicoInput.IsPress(message, 1, 8), "Raw button signal");
            Assert(PicoInput.IsPress(message, 0, 9), "Button signal with Windows prefix");
            Assert(!PicoInput.IsPress(message, 0, 8), "Truncated signal");
            Assert(!PicoInput.IsPress(message, 1, 9), "Invalid bounds");
            for (int i = 0; i < message.Length; i++)
            {
                message[i] ^= 1;
                Assert(!PicoInput.IsPress(message, 0, 9), "Invalid signal byte at " + i);
                message[i] ^= 1;
            }

            var app = new Application();
            app.Startup += delegate {
                Assert(!app.MainWindow.IsVisible, "Tray startup should keep the window hidden");
                CheckLayout(app.MainWindow);
                ((Button)app.MainWindow.FindName("Quit")).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            };
            using (var signal = new EventWaitHandle(false, EventResetMode.AutoReset))
                Companion.Run(app, signal, true);
            Console.WriteLine("OK: HID validation, registration, device list, WPF layout, tray startup and shutdown.");
        }

        static void CheckLayout(Window window)
        {
            var status = (TextBlock)window.FindName("Status");
            Assert(status.Text == "Kein PicoKey erkannt" || status.Text == "Über USB verbunden", "Raw Input registration");
            Console.WriteLine(status.Text);
            Assert(((FrameworkElement)window.FindName("TestPanel")).Visibility == Visibility.Visible, "Web test panel");
            Assert(((Button)window.FindName("LocalTest")).IsEnabled, "Web test button");
            var content = (FrameworkElement)window.Content;
            content.Measure(new Size(608, double.PositiveInfinity));
            content.Arrange(new Rect(content.DesiredSize));
            content.UpdateLayout();
            var bitmap = new RenderTargetBitmap((int)content.ActualWidth, (int)content.ActualHeight, 96, 96, PixelFormats.Pbgra32);
            bitmap.Render(content);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(bitmap));
            using (var file = File.Create(@"obj\preview.png")) png.Save(file);
        }
    }
}
