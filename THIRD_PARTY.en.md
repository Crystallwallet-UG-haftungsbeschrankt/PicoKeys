# Sources and licenses

[Deutsch](THIRD_PARTY.md) · **English**

## PicoKeys 2

The project's own code in [firmware/v2/](firmware/v2/), build scripts, tests and Windows applications use the [GNU Affero General Public License, version 3 (AGPL-3.0-only)](LICENSE). PicoKeys 2 implements CTAP, CTAP message transport over HID, CBOR, the PIN protocol and encrypted passkey storage.

The enclosure, BOOTSEL plunger, print projects and previews use [CC BY 4.0](3D/LICENSE.txt). The [3D printing guide](3D/README.en.md#license-and-attribution) includes a suggested attribution.

## Pico 2 firmware libraries

[firmware/build.py](firmware/build.py) fetches three Git projects and uses the exact commits linked below. The Pico SDK also includes the separately licensed `pico_printf` component. The repository includes the [license texts](Lizenzen/) and [copyright notices](Lizenzen/Urheberhinweise.txt).

| Source revision | Purpose | License |
|---|---|---|
| [Raspberry Pi Pico SDK 2.3.1](https://github.com/raspberrypi/pico-sdk/tree/079c6f39023649b154152db30f1d781e884879bc) | RP2350 hardware, flash access and runtime support | [BSD-3-Clause](Lizenzen/Pico-SDK.txt) |
| [pico_printf in the Pico SDK](https://github.com/raspberrypi/pico-sdk/tree/079c6f39023649b154152db30f1d781e884879bc/src/rp2_common/pico_printf) | Formatted output by Marco Paland | [MIT](Lizenzen/Pico-Printf.txt) |
| [TinyUSB · 86ad6e5](https://github.com/hathach/tinyusb/tree/86ad6e56c1700e85f1c5678607a762cfe3aa2f47) | USB device stack and HID interfaces | [MIT](Lizenzen/TinyUSB.txt) |
| [Mbed TLS 3.6.8](https://github.com/Mbed-TLS/mbedtls/tree/82e69999f91126589a28b70dd75b69fbcabe2711) | AES, SHA-256, HMAC, HKDF, HMAC-DRBG, ECDH and ECDSA | [Apache-2.0 or GPL-2.0-or-later](Lizenzen/Mbed-TLS.txt) |

The [source file list](firmware/v2/crypto_sources.txt) and [configuration](firmware/v2/pk_mbedtls.h) show which parts of Mbed TLS the firmware uses.

## Build tools on the PC

- Python and Git fetch the sources. [CMake](https://cmake.org/licensing/) (BSD-3-Clause) and [Ninja](https://github.com/ninja-build/ninja/blob/master/COPYING) (Apache-2.0) manage the build.
- The Arm GNU Toolchain compiles and links the firmware for the RP2350. The installed toolchain provides license terms for each component, including the [GCC Runtime Library Exception](https://github.com/gcc-mirror/gcc/blob/releases/gcc-14.3.0/COPYING.RUNTIME) for files carrying that notice and the individual licenses of the [Newlib](https://sourceware.org/newlib/) C library.
- The build script checks the SHA-256 hashes of the Windows archives from [Pico SDK Tools v2.3.1-0](https://github.com/raspberrypi/pico-sdk-tools/releases/tag/v2.3.1-0). [picotool](https://github.com/raspberrypi/picotool/blob/2.3.1/LICENSE.TXT) (BSD-3-Clause) creates and inspects the UF2 file.

### Host tests only

The [host tests](firmware/v2/tests/run.py) use [Zig 0.14.1](https://github.com/ziglang/zig/blob/0.14.1/LICENSE) (MIT) as a C compiler and [Yubico's python-fido2 2.1.1](https://pypi.org/project/fido2/2.1.1/) to test CTAP against the simulator. Both tools stay on the PC. The python-fido2 package uses BSD-2-Clause with two exceptions. Its bundled pyu2f code uses Apache-2.0 and the Public Suffix List uses MPL-2.0.

## Windows applications

[PicoKeys](app/) uses the .NET Framework, WPF and Windows Raw Input installed on Windows. The [local browser test](webtest/) uses the Python standard library and the browser's WebAuthn and Web Crypto APIs. The automated JavaScript tests use Node.js. The runtimes are installed separately. No additional NuGet, Python or npm packages are needed for the browser test. The [previous native test](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/tree/v2.0.0-dev/test) shipped with 2.0.0-dev and is excluded from the current build.
