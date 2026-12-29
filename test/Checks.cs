using System;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Windows;
using System.Windows.Controls;

// Build-time checks only. The distributed Test.exe contains no signing logic.
static class Checks
{
    static int passed;
    static void Check(bool success, string label)
    {
        if (!success) throw new Exception("Failed: " + label);
        Console.WriteLine("OK  " + label);
        passed++;
    }

    static void Reject(Action operation, string label)
    {
        try { operation(); }
        catch (InvalidOperationException) { Check(true, label); return; }
        throw new Exception("Unexpected acceptance: " + label);
    }

    static byte[] Join(params byte[][] arrays)
    {
        return arrays.SelectMany(a => a).ToArray();
    }

    static byte[] Integer(byte[] value)
    {
        byte[] n = value.SkipWhile(v => v == 0).ToArray();
        if (n.Length == 0 || n[0] >= 128) n = Join(new byte[1], n);
        return Join(new byte[] { 2, (byte)n.Length }, n);
    }

    static byte[] Sign(ECDsaCng key, byte[] auth, byte[] client)
    {
        var digest = Credential.Hash(Join(auth, Credential.Hash(client)));
        var signature = key.SignHash(digest);
        var ints = Join(Integer(signature.Take(32).ToArray()), Integer(signature.Skip(32).ToArray()));
        return Join(new byte[] { 0x30, (byte)ints.Length }, ints);
    }

    static void Protocol()
    {
        byte[] rp = Credential.Hash(Encoding.UTF8.GetBytes("localhost"));
        byte[] id = { 7, 8, 9 };
        var client = Credential.ClientData(false);
        var other = Credential.ClientData(false);
        Check(!client.SequenceEqual(other) && Encoding.UTF8.GetString(client).Contains("webauthn.get") &&
            Encoding.UTF8.GetString(Credential.ClientData(true)).Contains("webauthn.create"), "New challenge, correct request types");

        using (var signer = new ECDsaCng(256))
        {
            Check(signer.Key.IsEphemeral, "Ephemeral test-only key");
            var pub = signer.Key.Export(CngKeyBlobFormat.EccPublicBlob);
            byte[] registration = Join(rp, new byte[] { 0x45 }, new byte[20], new byte[] { 0, 3 }, id,
                new byte[] { 0xa5, 1, 2, 3, 0x26, 0x20, 1, 0x21, 0x58, 0x20 }, pub.Skip(8).Take(32).ToArray(),
                new byte[] { 0x22, 0x58, 0x20 }, pub.Skip(40).ToArray());
            var key = Credential.Register(registration, id);
            byte[] auth = Join(rp, new byte[] { 5, 0, 0, 0, 1 });
            byte[] user = Credential.UserId;
            byte[] der = Sign(signer, auth, client);
            key.Verify(auth, id, user, der, client);
            Check(true, "Resident registration and ES256 signature");
            Reject(() => key.Verify(auth, id, user, der, other), "Different challenge");
            Reject(() => key.Verify(auth, user, user, der, client), "Different credential");
            Reject(() => key.Verify(auth, id, id, der, client), "Different account");
            Reject(() => key.Verify(auth, id, user, Join(der, id), client), "Malformed DER");
            der[der.Length - 1] ^= 1;
            Reject(() => key.Verify(auth, id, user, der, client), "Invalid signature");
            auth[0] ^= 1;
            Reject(() => key.Verify(auth, id, user, Sign(signer, auth, client), client), "Different RP hash");
            auth[0] ^= 1;
            foreach (byte flags in new byte[] { 1, 4, 13, 21, 69 })
            {
                auth[32] = flags;
                Reject(() => key.Verify(auth, id, user, Sign(signer, auth, client), client),
                    "Invalid flags 0x" + flags.ToString("X2"));
            }
            Reject(() => Credential.Register(registration.Take(65).ToArray(), id), "Incomplete COSE key");
            registration[62] = 0x25;
            Reject(() => Credential.Register(registration, id), "Incorrect algorithm");
        }
    }

    [STAThread]
    static void Main()
    {
        Check(WindowsAuth.WebAuthNGetApiVersionNumber() >= 1, "Local Windows WebAuthn library");
        var att = typeof(WindowsAuth).GetNestedType("AttestationV3", System.Reflection.BindingFlags.NonPublic);
        var assertion = typeof(WindowsAuth).GetNestedType("AssertionV4", System.Reflection.BindingFlags.NonPublic);
        Check(Marshal.OffsetOf(att, "transport").ToInt32() == (IntPtr.Size == 8 ? 112 : 56), "Attestation ABI");
        Check(Marshal.OffsetOf(assertion, "transport").ToInt32() == (IntPtr.Size == 8 ? 120 : 68), "Assertion ABI");
        var app = new Application();
        var demo = new Demo();
        Check(((Button)demo.Window.FindName("Create")).IsEnabled && !((Button)demo.Window.FindName("SignIn")).IsEnabled,
            "Window loads without prompting for a passkey");
        var root = (FrameworkElement)demo.Window.Content;
        root.Measure(new Size(545, 900));
        Check(root.DesiredSize.Width <= 545 && root.DesiredSize.Height < 600 && root.DesiredSize.Height > 300,
            "Window content fits (" + root.DesiredSize + ")");
        Protocol();
        app.Shutdown();
        Console.WriteLine(passed + " checks passed without contacting an authenticator.");
    }
}
