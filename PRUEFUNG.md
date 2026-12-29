# PicoKeys 2 · Prüfbericht

**Deutsch** · [English](PRUEFUNG.en.md) · [Anleitung](README.md)

**Entwicklungsstand `2.0.0-dev`.** Der RP2350-Build, die PC-Tests und ein lokaler WebAuthn-Test auf einem echten Raspberry Pi Pico 2 sind bestanden.

## Prüfung am Gerät

Getestet wurde ein Raspberry Pi Pico 2 mit RP2350 A2 und 4 MiB Flash. Zum Einsatz kamen die unten bezeichnete UF2, ein Windows-PC, python-fido2 2.1.1 und ein lokaler WebAuthn-Dienst unter dem reservierten Namen `login.example.invalid`. Der Client griff direkt auf die FIDO-HID-Schnittstelle zu. Die Tastendrücke erfolgten am Board.

| Schritt | Ergebnis |
|---|---|
| Installation | Alle 4.194.304 gelöschten Flash-Bytes vor dem Aufspielen geprüft. Die programmierte Firmware stimmte mit der UF2 überein. |
| USB | Windows meldete beide HID-Schnittstellen als betriebsbereit. CTAP-Initialisierung, getInfo und Ping mit 320 Bytes bestanden. |
| PIN | Registrierung und Anmeldung ohne Autorisierung wurden mit CTAP 0x36 abgelehnt. Die temporäre PIN wurde mit Protokoll 2 gesetzt und geändert. Der leere Speicher meldete 32 freie Plätze. |
| Registrierung | Nach dem Druck auf BOOTSEL bestätigte der Client die ES256-Selbstattestierung, die Anwesenheit und die Benutzerprüfung. |
| Stromunterbrechung | Pico abgezogen und wieder eingesteckt. PIN-Protokoll 1 entsperrte denselben auffindbaren Passkey. 31 Plätze waren frei. |
| Anmeldung | Eine Anfrage lief nach 30 Sekunden mit CTAP 0x2F ab. Beim nächsten Versuch bestätigte der Tastendruck die Anmeldung. Der lokale Dienst prüfte die ES256-Signatur, Konto, Dienstkennung, Anwesenheit und Benutzerprüfung erfolgreich. |
| Abschluss | Firmware erneut verglichen, alle 4 MiB einschließlich Test-PIN und Test-Passkey gelöscht und den leeren Zustand geprüft. Dieselbe UF2 erneut installiert und verglichen. Nach dem Neustart meldete das Gerät keine PIN und acht verfügbare Versuche. |

## Build und PC-Tests

| Bereich | Ergebnis |
|---|---|
| [Firmware-Build](firmware/build.py) | GNU Arm GCC 14.3.1 erzeugt eine UF2 für den Pico 2. Die Prüfung kontrolliert die Quellpfade, beide HID-Deskriptoren, den Abstand zum Speicherbereich und mindestens 32 KiB Stack. Die BOOTSEL-Abfrage liegt im RAM. |
| [CBOR](firmware/v2/tests/cbor_test.c) | Kanonische Kodierung, UTF-8, Zahlen- und Puffergrenzen sowie fehlerhafte Eingaben bestanden. |
| [USB-Protokoll](firmware/v2/tests/hid_test.c) | Paketfolge, mehrere Kanäle, Abbruch, Zeitablauf, Trennen und Entprellen der Taste mit simulierten Zuständen bestanden. |
| [CTAP](firmware/v2/tests/ctap_test.c) | Unvollständige und fehlerhafte Nachrichten, eingeschränkte Berechtigungen, Folgeabfragen und Rücksetzen geprüft. |
| [Speicher](firmware/v2/tests/vault_test.c) | Kapazitätsgrenze, PIN-Wechsel, Fehlversuche, manipulierte Daten, unterbrochene Schreib- und Löschvorgänge sowie Wiederanlauf in simuliertem Flash geprüft. |
| [FIDO2-Client](firmware/v2/tests/interop.py) | python-fido2 2.1.1 prüft die PIN-Protokolle 1 und 2 über 64-Byte-HID-Nachrichten. Für zwei Testkonten verifiziert der Client Registrierungs- und Anmeldesignaturen. Kontoverwaltung, Sperren, Neustart und Zurücksetzen bestanden. |
| Lokaler WebAuthn-Dienst | Ein lokaler Fido2Server akzeptierte die Registrierung und prüfte nach dem Neustart des Simulators zwei Anmeldungen mit neuen Zufallswerten. Sowohl die freie Kontosuche als auch die Auswahl per Schlüsselkennung funktionierte. Es gab keinen Kontakt zu einem Onlinedienst. |
| [Windows-App](app/Tests.cs) | Tastennachricht, Geräteerkennung, Fensteraufbau und Hintergrundbetrieb bestanden. |
| [Lokaler WebAuthn-Test](test/Checks.cs) | 21 Prüfungen bestanden, darunter ungültige Signaturen, falsche Konten und fehlende Bestätigung. |

Ein frischer Klon des öffentlichen Zweigs lieferte mit diesen Werkzeugen eine bytegleiche UF2.

SHA-256 von `PicoKeys-2-dev.uf2` für diesen Windows-Build

```text
f52b8c2360fb2e0ca264698a5540b47945b37125450ac370b88b4b654756409a
```

## Umfang und offene Prüfungen

Der [Simulator](firmware/v2/tests/simulator.c) verwendet den C-Code für HID, CTAP, PIN, Kryptografie und Speicherung. Er ersetzt das Board, die Zeit, den Taster, den Zufallsgenerator und den Flash durch Funktionen auf dem PC. Alle erzeugten Konten und Schlüssel sind Testdaten. Die Testdatei für den simulierten Flash wird anschließend entfernt.

Die Hardware-Zufallsquelle wurde beim Erzeugen der Schlüssel verwendet. Ihre Entropie wurde nicht unabhängig vermessen. Tests mit dem Windows-PIN-Dialog, echten Diensten, Mobilgeräten und einem montierten Gehäuse sowie eine unabhängige Sicherheitsprüfung stehen aus. Die [Anleitung](README.md) beschreibt den Nachbau und die Grenzen der Speicherung.

Technische Referenzen sind die [CTAP-Spezifikation der FIDO Alliance](https://fidoalliance.org/specs/fido-v2.2-ps-20250714/fido-client-to-authenticator-protocol-v2.2-ps-20250714.html) und das [RP2350-Datenblatt, Abschnitt 12.12](https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008373-DS-2-rp2350-datasheet.pdf#page=1214).
