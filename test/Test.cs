using System;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;

[assembly: AssemblyTitle("PicoKeys · Lokaler Test")]
[assembly: AssemblyDescription("Lokaler WebAuthn-Test für den Pico 2")]
[assembly: AssemblyVersion("1.0.0.0")]

internal sealed class Demo
{
    internal readonly Window Window;
    private readonly TextBlock status;
    private readonly Button create, signIn;
    private Credential credential;
    private bool busy;

    [STAThread]
    private static void Main()
    {
        var application = new Application();
        application.Run(new Demo().Window);
    }

    internal Demo()
    {
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("Test.xaml"))
            Window = (Window)XamlReader.Load(stream);
        Window.MaxHeight = SystemParameters.WorkArea.Height;
        Window.MaxWidth = SystemParameters.WorkArea.Width;
        status = (TextBlock)Window.FindName("Status");
        create = (Button)Window.FindName("Create");
        signIn = (Button)Window.FindName("SignIn");
        create.Click += delegate { Request(true); };
        signIn.Click += delegate { Request(false); };
        Window.Closing += delegate(object sender, System.ComponentModel.CancelEventArgs e) { e.Cancel = busy; };
    }

    private async void Request(bool register)
    {
        if (busy) return;
        busy = true;
        create.IsEnabled = signIn.IsEnabled = false;
        status.Foreground = new SolidColorBrush(Color.FromRgb(0, 100, 84));
        status.Text = "Bitte im Windows-Dialog bestätigen oder abbrechen.";
        try
        {
            var handle = new WindowInteropHelper(Window).Handle;
            if (register)
            {
                credential = await Task.Run(() => WindowsAuth.Register(handle));
                status.Text = "Test-Passkey angelegt. Klicke auf „Anmeldung prüfen“ und wähle „Pico-Test“.";
            }
            else
            {
                await Task.Run(() => WindowsAuth.SignIn(handle, credential));
                status.Text = "Anmeldung erfolgreich. Die Signatur, die aktuelle Anfrage, das Testkonto, die Benutzerprüfung und die Bestätigung stimmen überein.";
            }
        }
        catch (Exception ex)
        {
            status.Foreground = new SolidColorBrush(Color.FromRgb(146, 54, 27));
            status.Text = ex is InvalidOperationException ? ex.Message :
                "Der Test konnte nicht abgeschlossen werden. Bitte Windows-WebAuthn und den USB-Schlüssel prüfen.";
        }
        finally
        {
            busy = false;
            create.IsEnabled = credential == null;
            signIn.IsEnabled = credential != null;
        }
    }
}
