using System;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

// Local, single-session relying party. Only the public key and credential ID are retained.
internal sealed class Credential
{
    internal const string Rp = "localhost";
    internal const string User = "Pico-Test";
    internal static readonly byte[] UserId = Hash(Encoding.ASCII.GetBytes("picokeys.local.demo.v1"));
    private static readonly byte[] RpHash = Hash(Encoding.ASCII.GetBytes(Rp));
    private readonly byte[] id;
    private readonly byte[] publicBlob;

    private Credential(byte[] id, byte[] publicBlob)
    {
        this.id = id;
        this.publicBlob = publicBlob;
    }

    internal static byte[] Hash(byte[] bytes)
    {
        using (var sha = SHA256.Create()) return sha.ComputeHash(bytes);
    }

    // The native API receives these exact bytes from us, not from a browser or peer.
    // A successful verification binds the assertion to this fresh challenge and origin.
    internal static byte[] ClientData(bool create)
    {
        var nonce = new byte[32];
        using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(nonce);
        string challenge = Convert.ToBase64String(nonce).TrimEnd('=').Replace('+', '-').Replace('/', '_');
        return Encoding.UTF8.GetBytes("{\"type\":\"webauthn." + (create ? "create" : "get") +
            "\",\"challenge\":\"" + challenge + "\",\"origin\":\"https://localhost\",\"crossOrigin\":false}");
    }

    internal static void Require(bool ok, string message)
    {
        if (!ok) throw new InvalidOperationException(message);
    }

    private static void CheckHeader(byte[] auth, bool registration)
    {
        Require(auth.Length >= 37 && auth.Take(32).SequenceEqual(RpHash),
            "Die Antwort gehört nicht zum lokalen Test.");
        byte flags = auth[32];
        Require((flags & 5) == 5, "Tastendruck oder Benutzerprüfung fehlt.");
        Require((flags & 0x18) == 0, "Der Passkey ist für Sicherungen freigegeben. Bitte USB-Schlüssel wählen.");
        Require(((flags & 0x40) != 0) == registration, "Unerwartetes Format der Anmeldedaten.");
    }

    internal static Credential Register(byte[] auth, byte[] id)
    {
        CheckHeader(auth, true);
        Require(auth.Length >= 55 && id.Length > 0 && id.Length <= 1023 &&
            auth[53] * 256 + auth[54] == id.Length && auth.Skip(55).Take(id.Length).SequenceEqual(id),
            "Die Kennung des Passkeys stimmt nicht überein.");

        // This demo accepts only a canonical CTAP2 COSE_Key with these fields.
        // EC2, ES256, P-256, 32-byte X and Y coordinates. Other algorithms are not requested.
        int offset = 55 + id.Length;
        byte[] prefix = { 0xa5, 1, 2, 3, 0x26, 0x20, 1, 0x21, 0x58, 0x20 };
        byte[] yPrefix = { 0x22, 0x58, 0x20 };
        Require(auth.Length >= offset + 77 && auth.Skip(offset).Take(10).SequenceEqual(prefix) &&
            auth.Skip(offset + 42).Take(3).SequenceEqual(yPrefix), "Kein gültiger ES256-Schlüssel.");

        // BCRYPT_ECCKEY_BLOB: BCRYPT_ECDSA_PUBLIC_P256_MAGIC, cbKey = 32, X, Y.
        var blob = new byte[72];
        Encoding.ASCII.GetBytes("ECS1").CopyTo(blob, 0);
        blob[4] = 32;
        Buffer.BlockCopy(auth, offset + 10, blob, 8, 32);
        Buffer.BlockCopy(auth, offset + 45, blob, 40, 32);
        using (CngKey.Import(blob, CngKeyBlobFormat.EccPublicBlob)) { }
        return new Credential((byte[])id.Clone(), blob);
    }

    // WebAuthn uses ASN.1 DER. Windows CNG expects two unsigned 32-byte integers.
    private static byte[] ToP1363(byte[] der)
    {
        const string invalid = "Ungültiges Signaturformat.";
        Require(der.Length >= 8 && der.Length <= 72 && der[0] == 0x30 && der[1] == der.Length - 2, invalid);
        var raw = new byte[64];
        int pos = 2;
        for (int i = 0; i < 2; i++)
        {
            Require(pos + 2 <= der.Length && der[pos++] == 2, invalid);
            int n = der[pos++];
            Require(n >= 1 && n <= 33 && pos + n <= der.Length && der[pos] < 128, invalid);
            if (der[pos] == 0)
            {
                Require(n > 1 && der[pos + 1] >= 128, invalid);
                pos++;
                n--;
            }
            Require(n <= 32, invalid);
            Buffer.BlockCopy(der, pos, raw, 32 * (i + 1) - n, n);
            pos += n;
        }
        Require(pos == der.Length, invalid);
        return raw;
    }

    internal void Verify(byte[] auth, byte[] credentialId, byte[] userId, byte[] signature, byte[] expectedClientData)
    {
        CheckHeader(auth, false);
        Require(id.SequenceEqual(credentialId) && UserId.SequenceEqual(userId),
            "Bitte den in diesem Fenster registrierten Passkey „Pico-Test“ auswählen.");
        using (var key = CngKey.Import(publicBlob, CngKeyBlobFormat.EccPublicBlob))
        using (var ecdsa = new ECDsaCng(key))
        {
            var digest = Hash(auth.Concat(Hash(expectedClientData)).ToArray());
            Require(ecdsa.VerifyHash(digest, ToP1363(signature)), "Die Signatur passt nicht zur aktuellen Anfrage.");
        }
    }
}
