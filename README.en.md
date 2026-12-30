# PicoKeys 2 for Raspberry Pi Pico 2

[Deutsch](README.md) · **English**

**PicoKeys 2.0.0-dev.1** · [Download Windows + Pico 2](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-Windows-Pico2.zip) · [Test report](PRUEFUNG.en.md) · [Firmware](firmware/v2/) · [Print files](3D/README.en.md) · [Licenses](THIRD_PARTY.en.md)

Turn a Pico 2 into a USB security key. It generates private keys on the board and stores up to **32 discoverable passkeys** in encrypted flash. Enter your PIN in the system dialog and confirm the sign-in with **BOOTSEL**. When no request is pending, the same button opens the Windows companion app if it is running in the background.

> [!WARNING]
> **For testing on a blank Pico 2 with 4 MiB of flash only.** Existing passkeys cannot be migrated. Flashing a configured security key can cost you access to your accounts. Use test accounts and keep an independent sign-in method. PicoKeys is not FIDO certified.

![KEYS enclosure with USB cutout and BOOTSEL opening](3D/KEYS.png)

**New in 2.0.0-dev.1** · The LED stays on during an active USB connection and blinks when you need to confirm a request. The [local browser test](webtest/README.md#english) needs Python 3.11+ and a current browser. It saves the public verification data for future sign-ins in the same browser profile. Select **Forget on this PC** to remove that record.

## Downloads

| File | Contents |
|---|---|
| [Windows and Pico 2](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-Windows-Pico2.zip) | Firmware, companion, local WebAuthn test and documentation |
| [Source package](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-Source.zip) | Source code, build scripts, host tests and pinned upstream sources |
| [3D printing](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-3D.zip) | Enclosure and BOOTSEL plunger with STL, 3MF and assembly instructions |
| [SHA-256 checksums](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/SHA256SUMS.txt) | SHA-256 for the downloads and individual programs |

Registration and sign-in were tested in a browser with a Pico 2. See the [test report](PRUEFUNG.en.md) for hardware and software coverage. This is a development build. The Windows app is in German. The browser test is available in English and German.

## Firmware components

| Function | PicoKeys 2 code |
|---|---|
| FIDO2 commands, passkey creation and management | [CTAP](firmware/v2/ctap.c) and [CBOR](firmware/v2/cbor.c) |
| PIN protocols 1 and 2, permissions and timeouts | [PIN](firmware/v2/pin.c) |
| Encrypted storage and recovery from interrupted writes | [Vault](firmware/v2/vault.c) and [cryptography](firmware/v2/crypto.c) |
| USB messaging, LED and BOOTSEL | [HID](firmware/v2/hid.c), [device control](firmware/v2/device.c) and [RP2350](firmware/v2/platform.c) |

PicoKeys 2 implements CTAP, CBOR, PIN handling and encrypted storage. The firmware uses the **Raspberry Pi Pico SDK** for hardware access, **TinyUSB** for USB and **Mbed TLS** for cryptography.

## Building from source

On Windows x64, install Git, Python 3.11 or later, CMake, Ninja, GNU Arm for `arm-none-eabi`, Windows PowerShell and .NET Framework 4.8. The script can also use tools from an existing STM32CubeIDE installation under `C:\ST`. [build.py](firmware/build.py) fetches three pinned Git revisions on demand and verifies the SHA-256 checksums of both Raspberry Pi tool archives. A short local path is recommended.

The source package includes three ZIP files under `firmware/sources/`. The builder verifies them against [sources.sha256](firmware/sources.sha256) before extraction.

For a full build with tests, install Node.js 24 for the browser checks. Run these commands from the project directory in PowerShell. The Python packages are used only for testing on the PC.

```powershell
python -m venv .tools\venv
$env:Path = "$PWD\.tools\venv\Scripts;$env:Path"
python -m pip install fido2==2.1.1 ziglang==0.14.1
.\build.ps1 -Test
```

| Command | Result |
|---|---|
| `python firmware/build.py --host` | Host tests with a simulated USB device and test keys |
| `.\build.ps1 -DesktopOnly -Test` | Windows companion and local WebAuthn application with self-tests |
| `.\build.ps1` | Firmware, Windows app and browser test without host tests |

Build output goes to **`out/v2-dev.1/`**. None of the build commands programs an attached Pico. The Windows app is unsigned.

## Testing on a separate blank Pico 2

1. Check that the test board is blank. Disconnect other security keys. Hold **BOOTSEL** while plugging in the board and release it when the **RP2350** drive appears.
2. Extract the entire Windows package. Copy only `PicoKeys-2-dev.uf2` to the test board. If you built it yourself, the file is in `out/v2-dev.1/`. After the reboot, Windows should detect a FIDO device and a separate HID interface for the button. [Raspberry Pi BOOTSEL guide](https://www.raspberrypi.com/documentation/microcontrollers/pico-series.html)
3. For normal use, plug in the Pico with the button released. FIDO2 operations work independently of the companion app.

## Setting a PIN and signing in

The Windows app uses German labels. The browser test has an **English** button at the top.

<img src="docs/PicoKeys-Windows.png" alt="PicoKeys on Windows with controls for PIN management, account settings and the local sign-in test" width="460">

1. Extract the Windows package into a new folder. Launch **PicoKeys.exe**. Keep the **webtest** subfolder next to it. To start the app in the background when Windows starts, select **Mit Windows im Hintergrund starten**. Clicking **X** closes the window. **Beenden** (Quit) also stops the app from listening for button presses.
2. Click **Anmeldeoptionen öffnen** (Open sign-in options). In Windows, go to **Accounts → Sign-in options → Security key → Manage** and set a separate PIN for the key. Use at least eight characters, preferably 16 or more random letters and digits. Enter the PIN only in the Windows Security dialog. See [Microsoft’s setup guide](https://support.microsoft.com/en-us/accounts-billing/work-school/set-up-a-security-key-as-your-verification-method).
3. On your first [offline test](webtest/README.md#english), select **Passkey lokal testen** (Test locally) → **English** → **Create passkey** and choose the USB security key. Use your existing security key PIN. After confirmation, select **Test sign-in**. You can sign in again later in the same browser profile. **Forget on this PC** removes only the ID and public key from the browser. The **Pico-Webtest** passkey for `localhost` stays on the Pico. Registering again may replace it.
4. Confirm only requests you initiated. Wait for Windows to finish before unplugging the board. Use test accounts only during development.

## What does the button do?

| Situation | Briefly press and release BOOTSEL |
|---|---|
| A sign-in or registration is waiting for confirmation | Confirms the request within the 30-second window. |
| No request is pending and PicoKeys is running in the system tray | Opens the PicoKeys window. |
| You’ve quit PicoKeys | Launch the app once to enable the button shortcut again. |

## Security and limitations

- The firmware supports discoverable ES256 passkeys with PIN and button confirmation. It uses self-attestation and a zero signature counter. U2F, non-discoverable credentials and private key export are not implemented.
- PINs must contain at least eight characters and fit within 63 UTF-8 bytes. After three consecutive failures, power-cycle the Pico. Eight total failures block the PIN. Entering the correct PIN before the block resets the counter.
- **Reset erases all passkeys and the PIN.** The CTAP reset command must arrive within ten seconds of power-up. A button press is required to confirm it.
- Two alternating banks occupy the last 64 KiB of flash. AES-256-GCM protects the records. The data key is wrapped with a key derived from the PIN hash, a random salt and the public board ID using 32,768 rounds of PBKDF2-HMAC-SHA-256. While unlocked, records are temporarily decrypted in the Pico’s RAM.
- A lookup index contains hashes of the relying party ID and random credential ID. A client with both values can check for a match before PIN entry. This check returns neither account names nor a valid sign-in signature.
- Physical access allows flash copying, rollback and offline PIN guessing. The board ID is public. The firmware remains replaceable and sets no permanent hardware locks.

## Parts and ordering links

| Quantity | Part | Purpose |
|---|---|---|
| 1 | [Raspberry Pi Pico 2 with headers · RPI-PICO2-H](https://www.berrybase.de/raspberry-pi-pico-2-rp2350-mikrocontroller-board-mit-headern) | RP2350, 4 MiB of flash and Micro-USB. The enclosure is designed for this model. |
| 1 | [USB-A to Micro-USB-B data cable · 50 cm](https://www.berrybase.de/usb-2.0-hi-speed-kabel-a-stecker-micro-b-stecker-0-50m-schwarz) | For PCs with USB-A or for use with the phone adapter below |
| 4 | [M2 × 12 mm countersunk screws · DIN 7991](https://fechtner-modellbau.de/Senkkopfschrauben-mit-Innen-6kant-DIN7991-Stahl-M2x12/13401) | To secure the lid to the base |
| As needed | [PETG filament · 1.75 mm](https://www.berrybase.de/esun-petg-basic-filament-1-75mm-1kg/farbton-black) | For the base, lid and plunger, in your choice of colors |

### Connecting to a phone with USB-C

- **Already have a USB-A data cable?** Connect it to your phone using a [USB-C OTG adapter with a USB-A socket](https://www.berrybase.de/usb-c-adapter-zu-usb-a-3.0-buchse-otg-pvc-gehaeuse-5-gbps-10-cm).
- **Prefer a single cable?** A [USB-C to Micro-B data cable](https://www.berrybase.de/usb-2.0-adapterkabel-usb-c-stecker-micro-b-stecker-schwarz) connects the Pico directly to your phone. It also works with a USB-C port on a PC.

Charge-only cables won’t work. Your phone must support USB host mode. Its operating system, the browser or app, and the service must all support external FIDO2 security keys with a PIN and discoverable passkeys. For an account you’ve already registered with the Pico, select **Security key** and press BOOTSEL only when prompted. Enter the key’s PIN only in a trusted system dialog.

**Mobile use is untested.** The companion app runs only on Windows. The firmware supports USB and has no NFC or Bluetooth support. See [Google’s Android guidance](https://support.google.com/accounts/answer/6103523?co=GENIE.Platform%3DAndroid&hl=en) and [WebKit’s notes on Safari](https://webkit.org/blog/11312/meet-face-id-and-touch-id-for-the-web/). PicoKeys lacks the certification Apple requires for [Apple Account security keys](https://support.apple.com/en-us/102637).

## Printing the enclosure

Print the base, lid and optional plunger at 100% scale. Each 3MF project includes a PETG profile for the Creality K2 with a 0.4 mm nozzle. The STL files contain only the geometry.

| Part | Creality Print | Other slicers |
|---|---|---|
| Base with key ring loops | [3MF](3D/KEYS_Unterteil_K2_PETG.3mf) | [STL](3D/KEYS_Unterteil.stl) |
| Lid with BOOTSEL opening | [3MF](3D/KEYS_Deckel_K2_PETG.3mf) | [STL](3D/KEYS_Deckel.stl) |
| Optional BOOTSEL plunger | [3MF](3D/KEYS_BOOTSEL_K2_PETG.3mf) | [STL](3D/KEYS_BOOTSEL.stl) |

Insert the plunger through the existing lid from the inside. Its flange keeps it captive without glue. Check that it moves freely and puts no pressure on BOOTSEL at rest.

![CAD rendering of the orange plunger fitted to the existing BOOTSEL opening in the KEYS lid](3D/KEYS_BOOTSEL.png)

[Dimensions, print settings and assembly](3D/README.en.md)

## Licenses

Crystallwallet UG (haftungsbeschränkt) publishes its code under [AGPL-3.0-only](LICENSE). The enclosure, button and previews are available under [CC BY 4.0 with attribution](3D/README.en.md#license-and-attribution). [Dependencies and license texts](THIRD_PARTY.en.md)
