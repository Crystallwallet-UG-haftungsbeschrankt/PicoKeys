using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.System32)]

// Structure prefixes and constants from https://github.com/microsoft/webauthn/blob/master/webauthn.h
internal static class WindowsAuth
{
    const string Dll = "webauthn.dll";
    const int CrossPlatform = 2, Required = 1, Usb = 1, NoAttestation = 1, ES256 = -7;

    [StructLayout(LayoutKind.Sequential)] struct Rp { public int version; public IntPtr id, name, icon; }
    [StructLayout(LayoutKind.Sequential)] struct User { public int version, size; public IntPtr id, name, icon, display; }
    [StructLayout(LayoutKind.Sequential)] struct Data { public int version, size; public IntPtr json, hashAlgorithm; }
    [StructLayout(LayoutKind.Sequential)] struct ListHeader { public int count; public IntPtr ptr; }
    [StructLayout(LayoutKind.Sequential)] struct Algorithm { public int version; public IntPtr type; public int value; }
    [StructLayout(LayoutKind.Sequential)] struct MakeOptions
    {
        public int version, timeout;
        public ListHeader excluded, extensions;
        public int attachment, requireResident, verification, attestation, flags;
    }
    [StructLayout(LayoutKind.Sequential)] struct GetOptions
    {
        public int version, timeout;
        public ListHeader allowed, extensions;
        public int attachment, verification, flags;
    }
    [StructLayout(LayoutKind.Sequential)] struct AttestationV3
    {
        public int version;
        public IntPtr format;
        public int authSize;
        public IntPtr auth;
        public int attSize;
        public IntPtr att;
        public int decodeType;
        public IntPtr decoded;
        public int objectSize;
        public IntPtr attObject;
        public int idSize;
        public IntPtr id;
        public ListHeader extensions;
        public int transport;
    }
    [StructLayout(LayoutKind.Sequential)] struct Descriptor
    {
        public int version, size;
        public IntPtr id, type;
    }
    [StructLayout(LayoutKind.Sequential)] struct AssertionV1
    {
        public int version, authSize;
        public IntPtr auth;
        public int signatureSize;
        public IntPtr signature;
        public Descriptor credential;
        public int userSize;
        public IntPtr user;
    }
    [StructLayout(LayoutKind.Sequential)] struct AssertionV4
    {
        public AssertionV1 v1;
        public ListHeader extensions;
        public int blobSize;
        public IntPtr blob;
        public int blobStatus;
        public IntPtr secret;
        public int transport;
    }

    [DllImport(Dll, ExactSpelling = true)]
    internal static extern int WebAuthNGetApiVersionNumber();
    [DllImport(Dll, ExactSpelling = true)]
    static extern int WebAuthNAuthenticatorMakeCredential(IntPtr owner, ref Rp rp, ref User user,
        ref ListHeader algorithms, ref Data client, ref MakeOptions options, out IntPtr attestation);
    [DllImport(Dll, ExactSpelling = true, CharSet = CharSet.Unicode)]
    static extern int WebAuthNAuthenticatorGetAssertion(IntPtr owner, string rp, ref Data client,
        ref GetOptions options, out IntPtr assertion);
    [DllImport(Dll, ExactSpelling = true)] static extern void WebAuthNFreeCredentialAttestation(IntPtr result);
    [DllImport(Dll, ExactSpelling = true)] static extern void WebAuthNFreeAssertion(IntPtr result);

    // Keep input pointers valid only for the duration of a Windows request.
    private sealed class Buffers : IDisposable
    {
        private readonly List<IntPtr> allocations = new List<IntPtr>();
        private IntPtr Alloc(int size)
        {
            IntPtr p = Marshal.AllocHGlobal(size);
            allocations.Add(p);
            return p;
        }
        public IntPtr Text(string text)
        {
            IntPtr p = Marshal.StringToHGlobalUni(text);
            allocations.Add(p);
            return p;
        }
        public IntPtr Bytes(byte[] data)
        {
            IntPtr p = Alloc(data.Length);
            Marshal.Copy(data, 0, p, data.Length);
            return p;
        }
        public Data Client(byte[] json)
        {
            return new Data { version = 1, size = json.Length, json = Bytes(json), hashAlgorithm = Text("SHA-256") };
        }
        public ListHeader Algorithms()
        {
            var algorithm = new Algorithm { version = 1, type = Text("public-key"), value = ES256 };
            IntPtr p = Alloc(Marshal.SizeOf(algorithm));
            Marshal.StructureToPtr(algorithm, p, false);
            return new ListHeader { count = 1, ptr = p };
        }
        public void Dispose()
        {
            foreach (IntPtr p in allocations) Marshal.FreeHGlobal(p);
        }
    }

    private static byte[] Copy(IntPtr ptr, int size, int max)
    {
        Credential.Require(ptr != IntPtr.Zero && size > 0 && size <= max, "Unvollständige Antwort des Schlüssels.");
        var result = new byte[size];
        Marshal.Copy(ptr, result, 0, size);
        return result;
    }

    private static void Check(int status, IntPtr result)
    {
        if (status == unchecked((int)0x80090036) || status == unchecked((int)0x800704C7))
            throw new InvalidOperationException("Vorgang in Windows abgebrochen.");
        Credential.Require(status == 0 && result != IntPtr.Zero,
            "Windows konnte den Vorgang nicht abschließen (0x" + status.ToString("X8") + "). USB-Schlüssel prüfen.");
    }

    internal static Credential Register(IntPtr owner)
    {
        using (var memory = new Buffers())
        {
            var rp = new Rp { version = 1, id = memory.Text(Credential.Rp), name = memory.Text("Pico-Test (lokal)") };
            var user = new User { version = 1, size = Credential.UserId.Length, id = memory.Bytes(Credential.UserId),
                name = memory.Text(Credential.User), display = memory.Text(Credential.User) };
            var client = memory.Client(Credential.ClientData(true));
            var algorithms = memory.Algorithms();
            var options = new MakeOptions { version = 1, timeout = 120000, attachment = CrossPlatform,
                requireResident = 1, verification = Required, attestation = NoAttestation };
            IntPtr ptr = IntPtr.Zero;
            try
            {
                int status = WebAuthNAuthenticatorMakeCredential(owner, ref rp, ref user, ref algorithms,
                    ref client, ref options, out ptr);
                Check(status, ptr);
                Credential.Require(Marshal.ReadInt32(ptr) >= 3, "Windows meldet keinen Übertragungsweg.");
                var result = (AttestationV3)Marshal.PtrToStructure(ptr, typeof(AttestationV3));
                Credential.Require(result.transport == Usb, "Bitte den USB-Sicherheitsschlüssel auswählen.");
                return Credential.Register(Copy(result.auth, result.authSize, 65536), Copy(result.id, result.idSize, 1023));
            }
            finally { if (ptr != IntPtr.Zero) WebAuthNFreeCredentialAttestation(ptr); }
        }
    }

    internal static void SignIn(IntPtr owner, Credential registered)
    {
        using (var memory = new Buffers())
        {
            var expected = Credential.ClientData(false);
            var client = memory.Client(expected);
            // Deliberately omit the allow-list: the key must discover the resident credential.
            var options = new GetOptions { version = 1, timeout = 120000, attachment = CrossPlatform, verification = Required };
            IntPtr ptr = IntPtr.Zero;
            try
            {
                int status = WebAuthNAuthenticatorGetAssertion(owner, Credential.Rp, ref client, ref options, out ptr);
                Check(status, ptr);
                var result = (AssertionV1)Marshal.PtrToStructure(ptr, typeof(AssertionV1));
                if (result.version >= 4)
                {
                    var details = (AssertionV4)Marshal.PtrToStructure(ptr, typeof(AssertionV4));
                    Credential.Require(details.transport == Usb, "Bitte den USB-Sicherheitsschlüssel auswählen.");
                }
                registered.Verify(Copy(result.auth, result.authSize, 65536),
                    Copy(result.credential.id, result.credential.size, 1023), Copy(result.user, result.userSize, 64),
                    Copy(result.signature, result.signatureSize, 72), expected);
            }
            finally { if (ptr != IntPtr.Zero) WebAuthNFreeAssertion(ptr); }
        }
    }
}
