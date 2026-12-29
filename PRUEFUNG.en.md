# PicoKeys 2 · Test report

[Deutsch](PRUEFUNG.md) · **English** · [Guide](README.en.md)

**Development version `2.0.0-dev`.** The RP2350 build, host tests and a local WebAuthn test on a physical Raspberry Pi Pico 2 passed.

## Physical device test

The device was a Raspberry Pi Pico 2 with an RP2350 A2 and 4 MiB of flash. The test used the UF2 identified below, a Windows PC, python-fido2 2.1.1 and a local relying party at the reserved name `login.example.invalid`. The client accessed the real FIDO HID interface directly. All button presses were physical.

| Step | Result |
|---|---|
| Installation | Checked all 4,194,304 bytes of erased flash before programming. Readback matched the UF2. |
| USB | Windows reported both HID interfaces as operational. CTAP initialization, getInfo and 320-byte ping passed. |
| PIN | Registration and sign-in without authorization returned CTAP 0x36. Setting and changing the temporary PIN with protocol 2 succeeded. The empty vault reported 32 available slots. |
| Registration | After pressing BOOTSEL the client verified the packed ES256 self-attestation, presence and user verification. |
| Power cycle | Unplugged and reconnected the board. PIN protocol 1 unlocked the same discoverable credential, with 31 slots remaining. |
| Sign-in | A request timed out after 30 seconds with CTAP 0x2F. A fresh request with a physical press passed. The local server verified the ES256 signature, account, relying party and user-verification and presence flags. |
| Final installation | Verified the firmware again, erased and checked all 4 MiB including the test PIN and credential, reinstalled the same UF2 and verified readback. After restart the device reported no PIN and eight attempts available. |

## Build and host tests

| Area | Result |
|---|---|
| [Firmware build](firmware/build.py) | GNU Arm GCC 14.3.1 produced a UF2 for Pico 2. The build checks source paths, both HID descriptors, separation from flash storage, a stack of at least 32 KiB and placement of BOOTSEL sampling code in RAM. |
| [CBOR](firmware/v2/tests/cbor_test.c) | Canonical encoding, UTF-8, integer limits, buffer bounds and malformed input passed. |
| [USB protocol](firmware/v2/tests/hid_test.c) | Packet sequencing, channel arbitration, cancellation, timeout, disconnection and button debounce passed with simulated inputs. |
| [CTAP](firmware/v2/tests/ctap_test.c) | Checked incomplete and malformed messages, scoped permissions, follow-up commands and reset. |
| [Storage](firmware/v2/tests/vault_test.c) | Checked capacity, PIN changes, retries, corrupted data, interrupted writes and erases, and recovery in simulated flash. |
| [FIDO2 client](firmware/v2/tests/interop.py) | python-fido2 2.1.1 exercised PIN protocols 1 and 2 over 64-byte HID packets. The client verified registration and sign-in signatures for two test accounts. Credential management, blocking, restart and reset passed. |
| Local WebAuthn service | A local Fido2Server accepted the registration and verified new challenges after restarting the simulator. Both account discovery and selecting an allowed credential worked. No network service was contacted. |
| [Windows companion](app/Tests.cs) | Button messages, device detection, window layout and tray behaviour passed. |
| [Local WebAuthn test](test/Checks.cs) | All 21 checks passed, including invalid signatures, mismatched accounts and missing user confirmation. |

A fresh clone of the public branch produced a byte-identical UF2 with this toolchain.

SHA-256 of `PicoKeys-2-dev.uf2` for this Windows build

```text
f52b8c2360fb2e0ca264698a5540b47945b37125450ac370b88b4b654756409a
```

## Scope and remaining checks

The [simulator](firmware/v2/tests/simulator.c) runs the C implementation of HID, CTAP, PIN handling, cryptography and storage. Host functions stand in for the board, clock, button, random source and flash. All keys and accounts are temporary test data. The simulated flash file is deleted afterwards.

Key generation used the board’s random source. Its entropy was not independently measured. Tests with the Windows PIN dialog, online services, mobile devices and an assembled enclosure, as well as an independent security review, are outstanding. See the [guide](README.en.md) for build instructions and storage limitations.

Technical references include the [FIDO Alliance CTAP specification](https://fidoalliance.org/specs/fido-v2.2-ps-20250714/fido-client-to-authenticator-protocol-v2.2-ps-20250714.html) and the [RP2350 datasheet, section 12.12](https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008373-DS-2-rp2350-datasheet.pdf#page=1214).
