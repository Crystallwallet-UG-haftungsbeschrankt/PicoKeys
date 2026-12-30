# Herkunft und Lizenzen

**Deutsch** · [English](THIRD_PARTY.en.md)

## PicoKeys 2

Der eigene Code in [firmware/v2/](firmware/v2/), die Build-Skripte, die Tests und die Windows-Programme stehen unter der [GNU Affero General Public License, Version 3 (AGPL-3.0-only)](LICENSE). PicoKeys 2 implementiert CTAP, die Übertragung von CTAP-Nachrichten über HID, CBOR, das PIN-Protokoll und die verschlüsselte Speicherung der Passkeys selbst.

Für Gehäuse, BOOTSEL-Knopf, Druckprojekte und Vorschauen gilt [CC BY 4.0](3D/LICENSE.txt). Die [3D-Anleitung](3D/README.md#lizenz-und-namensnennung) enthält einen Vorschlag für die Namensnennung.

## Bibliotheken der Pico-2-Firmware

[firmware/build.py](firmware/build.py) bezieht drei Git-Projekte und verwendet die unten verlinkten Commits. Das Pico SDK enthält zusätzlich die separat lizenzierte Komponente `pico_printf`. Die [Lizenztexte](Lizenzen/) und [Urheberhinweise](Lizenzen/Urheberhinweise.txt) liegen im Projekt.

| Quellstand | Einsatz | Lizenz |
|---|---|---|
| [Raspberry Pi Pico SDK 2.3.1](https://github.com/raspberrypi/pico-sdk/tree/079c6f39023649b154152db30f1d781e884879bc) | RP2350-Hardware, Flash-Zugriff und Laufzeitumgebung | [BSD-3-Clause](Lizenzen/Pico-SDK.txt) |
| [pico_printf im Pico SDK](https://github.com/raspberrypi/pico-sdk/tree/079c6f39023649b154152db30f1d781e884879bc/src/rp2_common/pico_printf) | Formatierte Ausgabe von Marco Paland | [MIT](Lizenzen/Pico-Printf.txt) |
| [TinyUSB · 86ad6e5](https://github.com/hathach/tinyusb/tree/86ad6e56c1700e85f1c5678607a762cfe3aa2f47) | USB-Gerätestack und HID-Schnittstellen | [MIT](Lizenzen/TinyUSB.txt) |
| [Mbed TLS 3.6.8](https://github.com/Mbed-TLS/mbedtls/tree/82e69999f91126589a28b70dd75b69fbcabe2711) | AES, SHA-256, HMAC, HKDF, HMAC-DRBG, ECDH und ECDSA | [Apache-2.0 oder GPL-2.0-or-later](Lizenzen/Mbed-TLS.txt) |

Die [Liste der Quelldateien](firmware/v2/crypto_sources.txt) und die [Konfiguration](firmware/v2/pk_mbedtls.h) zeigen, welche Teile von Mbed TLS die Firmware verwendet.

## Werkzeuge auf dem PC

- Python und Git beschaffen die Quellen. [CMake](https://cmake.org/licensing/) (BSD-3-Clause) und [Ninja](https://github.com/ninja-build/ninja/blob/master/COPYING) (Apache-2.0) steuern den Build.
- Die Arm GNU Toolchain übersetzt und linkt die Firmware für den RP2350. Für die einzelnen Komponenten gelten die Lizenzen der installierten Toolchain. Dazu gehören die [GCC Runtime Library Exception](https://github.com/gcc-mirror/gcc/blob/releases/gcc-14.3.0/COPYING.RUNTIME) für entsprechend gekennzeichnete Dateien und die jeweiligen Lizenzhinweise der C-Bibliothek [Newlib](https://sourceware.org/newlib/).
- Das Build-Skript prüft die SHA-256-Werte der Windows-Archive aus [Pico SDK Tools v2.3.1-0](https://github.com/raspberrypi/pico-sdk-tools/releases/tag/v2.3.1-0). [picotool](https://github.com/raspberrypi/picotool/blob/2.3.1/LICENSE.TXT) (BSD-3-Clause) erstellt und prüft die UF2-Datei.

### Nur für Tests auf dem PC

Die [Host-Tests](firmware/v2/tests/run.py) verwenden [Zig 0.14.1](https://github.com/ziglang/zig/blob/0.14.1/LICENSE) (MIT) als C-Compiler und [Yubicos python-fido2 2.1.1](https://pypi.org/project/fido2/2.1.1/) für die Prüfung des CTAP-Protokolls am Simulator. Beide Werkzeuge bleiben auf dem PC. Für python-fido2 gilt BSD-2-Clause mit zwei Ausnahmen. Der enthaltene Code aus pyu2f steht unter Apache-2.0 und die Public Suffix List unter MPL-2.0.

## Windows-Programme

[PicoKeys](app/) verwendet das auf Windows installierte .NET Framework mit WPF und Windows Raw Input. Der [lokale Browser-Test](webtest/) verwendet die Python-Standardbibliothek sowie WebAuthn und Web Crypto im Browser. Die automatisierten JavaScript-Tests laufen mit Node.js. Die Laufzeitumgebungen sind separat installiert. Es werden keine zusätzlichen NuGet-, Python- oder npm-Pakete für den Browser-Test benötigt. Der [frühere native Test](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/tree/v2.0.0-dev/test) gehörte zu 2.0.0-dev und ist im aktuellen Build nicht enthalten.
