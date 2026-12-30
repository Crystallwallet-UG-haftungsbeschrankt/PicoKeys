# PicoKeys 2 · Test report

[Deutsch](PRUEFUNG.md) · **English** · [Guide](README.en.md)

**[PicoKeys v2.0.0-dev.1](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/tag/v2.0.0-dev.1)** · Development build

## Physical Pico 2 running `2.0.0-dev.1`

The firmware was installed on the connected Raspberry Pi Pico 2. Readback of the program area matched the UF2. The tester confirmed that the LED stayed on while the USB connection was active. Both passkey registration and subsequent sign-in succeeded in the [local browser test](webtest/README.md#english) for `localhost`.

**Saving and forgetting the browser record were added later and tested only in simulation.** The browser stores the credential ID and public key. “Forget on this PC” removes that browser entry. The passkey remains on the Pico.

SHA-256 of the installed `PicoKeys-2-dev.uf2`

```text
ec31ebb31e0ab1fa2849b1cabc0ca19773b7f9bc4c0f9f6b7f8cd18bc97aa695
```

## Build and host tests for `2.0.0-dev.1`

| Area | Result |
|---|---|
| [Firmware build](firmware/build.py) | GNU Arm GCC 14.3.1 and Pico SDK 2.3.1 produced the UF2. The build checked source paths, both HID descriptors, separation of program and credential storage, a stack of at least 32 KiB and placement of BOOTSEL sampling code in RAM. |
| [CBOR](firmware/v2/tests/cbor_test.c) | Canonical encoding, UTF-8, integer limits, buffer bounds and malformed input passed. |
| [USB protocol](firmware/v2/tests/hid_test.c) | Packet sequencing, channel arbitration, cancellation, timeout, disconnection, button debounce and LED control passed with simulated inputs. |
| [CTAP](firmware/v2/tests/ctap_test.c) | Checked incomplete and malformed messages, scoped permissions, follow-up commands and reset. |
| [Storage](firmware/v2/tests/vault_test.c) | Checked capacity, PIN changes, retries, corrupted data, interrupted writes and erases, and recovery in simulated flash. |
| [FIDO2 client](firmware/v2/tests/interop.py) | python-fido2 exercised PIN protocols 1 and 2 over 64-byte HID packets and verified registration and sign-in signatures for two test accounts. Credential management, blocking, restart and reset passed. |
| Local WebAuthn service | A local Fido2Server accepted registration and verified two sign-ins with fresh challenges after the simulator restarted. Both account discovery and selecting an allowed credential worked. No network service was contacted. |
| [Windows companion](app/Tests.cs) | Checked button messages, device detection, window layout, the browser test button, tray startup and shutdown. |

The [simulator](firmware/v2/tests/simulator.c) runs the C implementation of HID, CTAP, PIN handling, cryptography and storage. Host functions stand in for the board, clock, button, random source and flash.

### Local browser test

All **6 Python tests** and **43 JavaScript tests** passed. The Python tests used the local loopback interface. The JavaScript tests ran under Node.js with simulated browser functions and freshly generated test keys.

| Tests | Coverage |
|---|---|
| [6 server tests](webtest/tests/test_server.py) | Binding to `127.0.0.1`, permitted files, host and origin checks, HTTP headers, rejection of data submissions and starting the server again. |
| [12 user interface tests](webtest/tests/app_test.mjs) | Registration, sign-in, cancellation, language switching and reopening a tab. Tests also covered an incorrect public key, blocked or corrupted browser storage, confirmation before forgetting a record and updates in other tabs. |
| [31 WebAuthn tests](webtest/tests/verify_test.mjs) | Valid ES256 signatures and rejection of incorrect origins, challenges, relying party IDs or user handles, missing user presence or verification, and malformed DER signatures. |

## Earlier tests on `2.0.0-dev`

These results come from the previous test report. The full procedure was not repeated on a physical device for `2.0.0-dev.1`. The earlier test used python-fido2 2.1.1 on Windows to access a Pico 2 with an RP2350 A2 and 4 MiB of flash directly over FIDO HID. The local relying party used `login.example.invalid`.

| Step | Historical result |
|---|---|
| Installation and USB | Checked all 4 MiB after erasure and verified the program against the UF2. Both HID interfaces, CTAP initialization, getInfo and a 320-byte ping worked. |
| PIN and registration | Registration and sign-in without authorization returned CTAP `0x36`. The test PIN was set and changed with protocol 2. The empty vault reported 32 available slots. After a BOOTSEL press, the client verified ES256 self-attestation, user presence and user verification. |
| Power cycle | After unplugging and reconnecting the board, PIN protocol 1 unlocked the same credential, with 31 slots remaining. |
| Sign-in | A request timed out after 30 seconds with CTAP `0x2F`. On the next attempt with a button press, the service verified the ES256 signature, account, relying party, user presence and user verification. |
| Final installation | After another erase and verification of all 4 MiB, the earlier UF2 was installed again and verified. The device reported no PIN and eight attempts available. |

For that earlier build, a fresh clone produced a byte-identical UF2 with SHA-256 `f52b8c2360fb2e0ca264698a5540b47945b37125450ac370b88b4b654756409a`. The 21 passing checks for the [earlier Windows test](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/blob/v2.0.0-dev/test/Checks.cs) also belong to that version.

## Remaining checks

Saving and forgetting the record still need testing in a real browser with a Pico. Tests with online services, mobile devices and an assembled enclosure, along with an independent security review, remain outstanding. The entropy of the hardware random source has not been independently measured. See the [guide](README.en.md) for build instructions and storage limitations.

Technical references include the [FIDO Alliance CTAP specification](https://fidoalliance.org/specs/fido-v2.2-ps-20250714/fido-client-to-authenticator-protocol-v2.2-ps-20250714.html) and the [RP2350 datasheet, section 12.12](https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008373-DS-2-rp2350-datasheet.pdf#page=1214).
