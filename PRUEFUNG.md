# PicoKeys 2 · Prüfbericht

**Deutsch** · [English](PRUEFUNG.en.md) · [Anleitung](README.md)

**[PicoKeys v2.0.0-dev.1](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/tag/v2.0.0-dev.1)** · Entwicklungsstand

## Prüfung am Pico 2 mit `2.0.0-dev.1`

Auf dem angeschlossenen Raspberry Pi Pico 2 wurde die Firmware installiert und der Programmbereich mit der UF2 verglichen. Die Daten stimmten überein. Am Gerät wurde bestätigt, dass die LED bei aktiver USB-Verbindung dauerhaft leuchtete. Im [lokalen Browser-Test](webtest/README.md) für `localhost` gelangen sowohl die Registrierung eines Passkeys als auch die anschließende Anmeldung.

**Das Speichern und Vergessen im Browser wurde erst danach ergänzt und nur simuliert geprüft.** Der Browser speichert dafür die Kennung und den öffentlichen Schlüssel. „Auf diesem PC vergessen“ entfernt diesen Eintrag im Browser. Der Passkey bleibt auf dem Pico.

SHA-256 der installierten Datei `PicoKeys-2-dev.uf2`

```text
ec31ebb31e0ab1fa2849b1cabc0ca19773b7f9bc4c0f9f6b7f8cd18bc97aa695
```

## Build und PC-Tests für `2.0.0-dev.1`

| Bereich | Ergebnis |
|---|---|
| [Firmware-Build](firmware/build.py) | GNU Arm GCC 14.3.1 und Pico SDK 2.3.1 erzeugten die UF2. Geprüft wurden die Quellpfade, beide HID-Deskriptoren, die Trennung von Programm- und Schlüsselspeicher, mindestens 32 KiB Stack und die BOOTSEL-Abfrage im RAM. |
| [CBOR](firmware/v2/tests/cbor_test.c) | Kanonische Kodierung, UTF-8, Zahlen- und Puffergrenzen sowie fehlerhafte Eingaben bestanden. |
| [USB-Protokoll](firmware/v2/tests/hid_test.c) | Paketfolge, mehrere Kanäle, Abbruch, Zeitablauf, Trennen, Entprellen der Taste und LED-Steuerung mit simulierten Zuständen bestanden. |
| [CTAP](firmware/v2/tests/ctap_test.c) | Unvollständige und fehlerhafte Nachrichten, eingeschränkte Berechtigungen, Folgeabfragen und Rücksetzen geprüft. |
| [Speicher](firmware/v2/tests/vault_test.c) | Kapazitätsgrenze, PIN-Wechsel, Fehlversuche, manipulierte Daten, unterbrochene Schreib- und Löschvorgänge sowie Wiederanlauf in simuliertem Flash geprüft. |
| [FIDO2-Client](firmware/v2/tests/interop.py) | python-fido2 prüfte die PIN-Protokolle 1 und 2 über 64-Byte-HID-Nachrichten und verifizierte Registrierungs- und Anmeldesignaturen für zwei Testkonten. Kontoverwaltung, Sperren, Neustart und Zurücksetzen bestanden. |
| Lokaler WebAuthn-Dienst | Ein lokaler Fido2Server akzeptierte die Registrierung und prüfte nach dem Neustart des Simulators zwei Anmeldungen mit neuen Zufallswerten. Die freie Kontosuche und die Auswahl per Schlüsselkennung funktionierten. Es gab keinen Kontakt zu einem Onlinedienst. |
| [Windows-App](app/Tests.cs) | Tastennachrichten, Geräteerkennung, Fensteraufbau, Schaltfläche für den Browser-Test sowie Start und Beenden im Hintergrund geprüft. |

Der [Simulator](firmware/v2/tests/simulator.c) verwendet den C-Code für HID, CTAP, PIN, Kryptografie und Speicherung. Funktionen auf dem PC ersetzen das Board, die Zeitquelle, die Taste, den Zufallsgenerator und den Flash.

### Lokaler Browser-Test

Alle **6 Python-Tests** und **43 JavaScript-Tests** bestanden. Die Python-Tests nutzten die lokale Loopback-Schnittstelle. Die JavaScript-Tests liefen unter Node.js mit simulierten Browserfunktionen und eigens erzeugten Testschlüsseln.

| Tests | Geprüfte Funktionen |
|---|---|
| [6 Server-Tests](webtest/tests/test_server.py) | Bindung an `127.0.0.1`, erlaubte Dateien, Host und Ursprung, HTTP-Header, Zurückweisen von Datenübermittlungen und erneuter Start. |
| [12 Tests der Oberfläche](webtest/tests/app_test.mjs) | Registrierung, Anmeldung, Abbruch, Sprachwechsel und erneutes Öffnen. Die Tests prüften auch einen falschen öffentlichen Schlüssel, blockierten oder beschädigten Browserspeicher, die Bestätigung vor dem Vergessen und die Aktualisierung anderer Tabs. |
| [31 WebAuthn-Tests](webtest/tests/verify_test.mjs) | Gültige ES256-Signaturen sowie die Ablehnung falscher Ursprünge, Challenges, Dienst- oder Kontokennungen, fehlender Anwesenheit oder Benutzerprüfung und fehlerhafter DER-Signaturen. |

## Frühere Prüfungen mit `2.0.0-dev`

Die folgenden Ergebnisse stammen aus dem vorherigen Prüfbericht. Dieser vollständige Ablauf wurde für `2.0.0-dev.1` am Gerät nicht wiederholt. Beim damaligen Test griff python-fido2 2.1.1 unter Windows direkt über FIDO-HID auf einen Pico 2 mit RP2350 A2 und 4 MiB Flash zu. Der lokale Testdienst verwendete `login.example.invalid`.

| Schritt | Historisches Ergebnis |
|---|---|
| Installation und USB | Alle 4 MiB nach dem Löschen geprüft und das Programm mit der UF2 verglichen. Beide HID-Schnittstellen, CTAP-Initialisierung, getInfo und ein Ping mit 320 Bytes funktionierten. |
| PIN und Registrierung | Ohne Autorisierung meldeten Registrierung und Anmeldung CTAP `0x36`. Die Test-PIN wurde mit Protokoll 2 gesetzt und geändert. Der leere Speicher meldete 32 freie Plätze. Nach dem Druck auf BOOTSEL verifizierte der Client die ES256-Selbstattestierung, Anwesenheit und Benutzerprüfung. |
| Erneutes Anschließen | Nach Abziehen und Wiedereinstecken war derselbe Passkey mit PIN-Protokoll 1 verfügbar. 31 Plätze blieben frei. |
| Anmeldung | Eine Anfrage lief nach 30 Sekunden mit CTAP `0x2F` ab. Beim nächsten Versuch mit Tastendruck prüfte der Dienst die ES256-Signatur, das Konto, die Dienstkennung, Anwesenheit und Benutzerprüfung erfolgreich. |
| Abschluss | Nach erneutem Löschen und Prüfen aller 4 MiB wurde die damalige UF2 erneut installiert und verglichen. Das Gerät meldete keine PIN und acht verfügbare Versuche. |

Beim früheren Build lieferte ein frischer Klon eine bytegleiche UF2 mit SHA-256 `f52b8c2360fb2e0ca264698a5540b47945b37125450ac370b88b4b654756409a`. Die 21 bestandenen Prüfungen des [früheren Windows-Tests](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/blob/v2.0.0-dev/test/Checks.cs) gehören ebenfalls zu diesem Stand.

## Offene Prüfungen

Das Speichern und Vergessen des Eintrags muss noch in einem echten Browser mit Pico getestet werden. Tests mit Onlinediensten, Mobilgeräten und montiertem Gehäuse sowie eine unabhängige Sicherheitsprüfung stehen aus. Die Entropie der Hardware-Zufallsquelle wurde nicht unabhängig vermessen. Die [Anleitung](README.md) beschreibt den Nachbau und die Grenzen der Speicherung.

Technische Referenzen sind die [CTAP-Spezifikation der FIDO Alliance](https://fidoalliance.org/specs/fido-v2.2-ps-20250714/fido-client-to-authenticator-protocol-v2.2-ps-20250714.html) und das [RP2350-Datenblatt, Abschnitt 12.12](https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008373-DS-2-rp2350-datasheet.pdf#page=1214).
