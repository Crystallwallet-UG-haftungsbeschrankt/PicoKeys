# PicoKeys 2 für Raspberry Pi Pico 2

**Deutsch** · [English](README.en.md)

**PicoKeys 2.0.0-dev.1** · [Windows und Pico 2 herunterladen](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-Windows-Pico2.zip) · [Prüfbericht](PRUEFUNG.md) · [Firmware](firmware/v2/) · [Druckdateien](3D/) · [Lizenzen](THIRD_PARTY.md)

Der Pico 2 dient als USB-Sicherheitsschlüssel. Er erzeugt die privaten Schlüssel auf dem Board und speichert bis zu **32 auffindbare Passkeys** verschlüsselt im Flash. Du gibst die PIN im Systemdialog ein und bestätigst die Anmeldung mit **BOOTSEL**. Im Leerlauf öffnet dieselbe Taste die Windows-App, sofern sie im Hintergrund läuft.

> [!WARNING]
> **Nur für Tests auf einem leeren Pico 2 mit 4 MiB Flash.** Vorhandene Passkeys können nicht übernommen werden. Das Aufspielen auf einen eingerichteten Schlüssel kann den Zugang zu Konten kosten. Verwende Testkonten und behalte einen unabhängigen Anmeldeweg. PicoKeys ist nicht FIDO-zertifiziert.

![KEYS-Gehäuse mit USB-Aussparung und BOOTSEL-Öffnung](3D/KEYS.png)

**Neu in 2.0.0-dev.1** · Bei aktiver USB-Verbindung leuchtet die LED dauerhaft. Sie blinkt, wenn du eine Anfrage bestätigen sollst. Der [lokale Browser-Test](webtest/README.md) benötigt Python ab 3.11 und einen aktuellen Browser. Er speichert die öffentlichen Prüfdaten für die nächste Anmeldung im selben Browserprofil. Über **Auf diesem PC vergessen** kannst du sie entfernen.

## Downloads

| Datei | Inhalt |
|---|---|
| [Windows und Pico 2](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-Windows-Pico2.zip) | Firmware, Begleit-App, lokaler WebAuthn-Test und Anleitung |
| [Quellpaket](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-Source.zip) | Quellcode, Build-Skripte, PC-Tests und festgelegte Drittquellen |
| [3D-Druck](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/PicoKeys-v2.0.0-dev.1-3D.zip) | Gehäuse und BOOTSEL-Knopf mit STL, 3MF und Montageanleitung |
| [SHA-256-Prüfsummen](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/releases/download/v2.0.0-dev.1/SHA256SUMS.txt) | SHA-256 der Downloads und einzelnen Programme |

Registrierung und Anmeldung wurden mit einem Pico 2 im Browser getestet. Der [Prüfbericht](PRUEFUNG.md) beschreibt die Hardware- und Softwaretests. Diese Version ist ein Entwicklungsstand. Die Windows-App ist deutsch, der Browser-Test ist auf Deutsch und Englisch verfügbar.

## Aufbau der Firmware

| Aufgabe | Code in PicoKeys 2 |
|---|---|
| FIDO2-Befehle, Anlegen und Verwalten von Passkeys | [CTAP](firmware/v2/ctap.c) und [CBOR](firmware/v2/cbor.c) |
| PIN-Protokolle 1 und 2, Zugriffsrechte, Zeitlimits | [PIN](firmware/v2/pin.c) |
| Verschlüsselter Speicher und Schutz vor unterbrochenen Schreibvorgängen | [Speicher](firmware/v2/vault.c) und [Kryptografie](firmware/v2/crypto.c) |
| USB-Nachrichten, LED und BOOTSEL | [HID](firmware/v2/hid.c), [Gerätesteuerung](firmware/v2/device.c) und [RP2350](firmware/v2/platform.c) |

PicoKeys 2 implementiert CTAP, CBOR, PIN-Verwaltung und verschlüsselte Speicherung selbst. Für die Hardware verwendet die Firmware das **Raspberry Pi Pico SDK**, für USB **TinyUSB** und für Kryptografie **Mbed TLS**.

## Aus dem Quellcode bauen

Für Windows x64 brauchst du Git, Python ab 3.11, CMake, Ninja, GNU Arm für `arm-none-eabi`, Windows PowerShell und .NET Framework 4.8. Das Skript findet die Build-Werkzeuge auch in einer vorhandenen STM32CubeIDE unter `C:\ST`. [build.py](firmware/build.py) lädt bei Bedarf drei festgelegte Git-Stände und prüft die SHA-256-Werte der beiden Raspberry-Pi-Werkzeugarchive. Ein kurzer lokaler Pfad ist empfehlenswert.

Im Quellpaket liegen drei ZIP-Dateien unter `firmware/sources/`. Das Build-Skript prüft sie vor dem Entpacken anhand von [sources.sha256](firmware/sources.sha256).

Für den kompletten Build mit Tests brauchst du zusätzlich Node.js 24 für die Browser-Tests. Führe diese Befehle im Projektordner in PowerShell aus. Die Python-Pakete dienen nur den Tests auf dem PC.

```powershell
python -m venv .tools\venv
$env:Path = "$PWD\.tools\venv\Scripts;$env:Path"
python -m pip install fido2==2.1.1 ziglang==0.14.1
.\build.ps1 -Test
```

| Befehl | Ergebnis |
|---|---|
| `python firmware/build.py --host` | Tests am PC mit simuliertem USB-Gerät und Testschlüsseln |
| `.\build.ps1 -DesktopOnly -Test` | Windows-App und lokaler WebAuthn-Test samt Selbsttests |
| `.\build.ps1` | Firmware, Windows-App und Browser-Test ohne PC-Tests |

Die Ergebnisse liegen in **`out/v2-dev.1/`**. Kein Build-Befehl beschreibt den angeschlossenen Pico. Die Windows-App ist nicht digital signiert.

## Test auf einem separaten, leeren Pico 2

1. Prüfe, dass das Testboard leer ist. Trenne andere Sicherheitsschlüssel. Halte beim Einstecken **BOOTSEL** gedrückt und lasse die Taste los, wenn das Laufwerk **RP2350** erscheint.
2. Entpacke das Windows-Paket vollständig. Kopiere ausschließlich `PicoKeys-2-dev.uf2` auf das Testboard. Bei einem eigenen Build liegt diese Datei unter `out/v2-dev.1/`. Nach dem Neustart sollte Windows ein FIDO-Gerät und eine eigene HID-Schnittstelle für den Taster erkennen. [Hinweise von Raspberry Pi](https://www.raspberrypi.com/documentation/microcontrollers/pico-series.html)
3. Stecke den Pico für den Normalbetrieb ohne gedrückte Taste ein. Die App wird für FIDO2-Anfragen nicht benötigt.

## PIN einrichten und anmelden

<img src="docs/PicoKeys-Windows.png" alt="PicoKeys unter Windows mit den Schaltflächen für die PIN-Verwaltung, Kontoeinstellungen und den lokalen Test" width="460">

1. Entpacke das Windows-Paket in einen neuen Ordner. Starte **PicoKeys.exe** und lasse den Unterordner **webtest** daneben. Aktiviere auf Wunsch **Mit Windows im Hintergrund starten**. Das **X** schließt das Fenster. **Beenden** beendet auch die Überwachung der Taste.
2. Klicke auf **Anmeldeoptionen öffnen**. Wähle **Konten → Anmeldeoptionen → Sicherheitsschlüssel → Verwalten** und füge eine separate Schlüssel-PIN hinzu. Verwende mindestens acht Zeichen, möglichst 16 oder mehr zufällige Buchstaben und Ziffern. Gib die PIN ausschließlich im Windows-Sicherheitsdialog ein. [Anleitung von Microsoft](https://support.microsoft.com/de-de/accounts-billing/work-school/set-up-a-security-key-as-your-verification-method)
3. Beim ersten [lokalen Test](webtest/README.md) wähle **Passkey lokal testen → Passkey erstellen** und den USB-Sicherheitsschlüssel. Verwende die vorhandene Schlüssel-PIN. Klicke nach der Bestätigung auf **Anmeldung testen**. Das funktioniert auch beim nächsten Start im selben Browserprofil. **Auf diesem PC vergessen** entfernt nur die öffentliche Kennung und den öffentlichen Schlüssel im Browser. Der Eintrag **Pico-Webtest** für `localhost` bleibt auf dem Pico. Eine erneute Registrierung kann ihn ersetzen.
4. Bestätige nur selbst gestartete Aktionen. Warte vor dem Abziehen, bis Windows die Aktion abgeschlossen hat. Verwende für die Entwicklung ausschließlich Testkonten.

## Was macht die Taste?

| Situation | BOOTSEL kurz drücken und loslassen |
|---|---|
| Eine Anmeldung oder Registrierung wartet auf Bestätigung | Bestätigt die Anfrage innerhalb von 30 Sekunden. |
| Kein Vorgang wartet, PicoKeys läuft im Infobereich | Öffnet das Fenster von PicoKeys. |
| PicoKeys wurde beendet | Starte die App einmal, um das Öffnen per Taste wieder zu aktivieren. |

## Schutz und Grenzen

- Die Firmware unterstützt auffindbare ES256-Passkeys mit PIN und Bestätigung. Sie verwendet Selbstattestierung und einen Signaturzähler von null. U2F, nicht auffindbare Schlüssel und ein Export privater Schlüssel sind nicht implementiert.
- Die PIN hat mindestens acht Zeichen und höchstens 63 UTF-8-Bytes. Nach drei aufeinanderfolgenden Fehlversuchen musst du den Pico neu anschließen. Nach acht Fehlversuchen insgesamt bleibt die PIN gesperrt. Eine richtige PIN vor der Sperre setzt den Zähler zurück.
- **Zurücksetzen löscht alle Passkeys und die PIN.** Der CTAP-Befehl zum Zurücksetzen muss in den ersten zehn Sekunden nach dem Einschalten eingehen und mit der Taste bestätigt werden.
- Die letzten 64 KiB des Flash enthalten zwei abwechselnd beschriebene Speicherbereiche. AES-256-GCM schützt die Einträge. Der Datenschlüssel wird mit einem aus PIN-Prüfwert, Zufallssalz und öffentlicher Board-ID abgeleiteten Schlüssel verschlüsselt. Die Ableitung nutzt PBKDF2-HMAC-SHA-256 mit 32.768 Durchläufen. Beim Entsperren liegen die Einträge vorübergehend im RAM des Pico.
- Ein Prüfindex enthält Hashwerte aus Dienstkennung und zufälliger Schlüsselkennung. Kennt der PC beide Werte, kann er vor der PIN-Eingabe prüfen, ob der Schlüssel vorhanden ist. Dabei werden weder Kontonamen noch eine gültige Anmeldesignatur geliefert.
- Wer physischen Zugriff hat, kann den Flash kopieren, einen alten Stand zurückspielen oder PINs außerhalb des Geräts ausprobieren. Die Board-ID ist öffentlich. Die Firmware setzt keine dauerhaften Hardwaresperren und kann ersetzt werden.

## Teile und Bestelllinks

| Menge | Bauteil | Verwendung |
|---|---|---|
| 1 | [Raspberry Pi Pico 2 mit Stiftleisten · RPI-PICO2-H](https://www.berrybase.de/raspberry-pi-pico-2-rp2350-mikrocontroller-board-mit-headern) | RP2350, 4 MiB Flash und Micro-USB. Das Gehäuse ist für diese Ausführung ausgelegt. |
| 1 | [USB-A auf Micro-USB-B · Datenkabel, 50 cm](https://www.berrybase.de/usb-2.0-hi-speed-kabel-a-stecker-micro-b-stecker-0-50m-schwarz) | Für PCs mit USB-A oder zusammen mit dem Handy-Adapter |
| 4 | [M2 × 12 mm Senkkopfschrauben · DIN 7991](https://fechtner-modellbau.de/Senkkopfschrauben-mit-Innen-6kant-DIN7991-Stahl-M2x12/13401) | Zum Verschrauben des Gehäuses |
| nach Bedarf | [PETG-Filament · 1,75 mm](https://www.berrybase.de/esun-petg-basic-filament-1-75mm-1kg/farbton-black) | Für Unterteil, Deckel und Knopf, Farben frei wählbar |

### USB-C am Handy

- **Du hast bereits ein USB-A-Datenkabel** – mit diesem [USB-C-OTG-Adapter auf USB-A-Buchse](https://www.berrybase.de/usb-c-adapter-zu-usb-a-3.0-buchse-otg-pvc-gehaeuse-5-gbps-10-cm) kannst du es am USB-C-Handy verwenden.
- **Du möchtest nur ein Kabel** – das [USB-C-auf-Micro-B-Datenkabel](https://www.berrybase.de/usb-2.0-adapterkabel-usb-c-stecker-micro-b-stecker-schwarz) verbindet Handy und Pico direkt. Es passt auch an einen PC mit USB-C.

Ein reines Ladekabel genügt nicht. Das Handy muss als USB-Host arbeiten. Betriebssystem, Browser oder App und Dienst müssen externe FIDO2-Schlüssel mit PIN und auffindbaren Passkeys unterstützen. Wähle bei einem bereits registrierten Konto **Sicherheitsschlüssel** und bestätige erst nach Aufforderung. Gib die Schlüssel-PIN nur im vertrauenswürdigen Systemdialog ein.

**Mobil noch ungetestet.** Die Windows-App läuft ausschließlich auf dem PC. Die Firmware unterstützt USB, kein NFC oder Bluetooth. Hinweise zur Plattform gibt es bei [Google für Android](https://support.google.com/accounts/answer/6103523?co=GENIE.Platform%3DAndroid&hl=de) und [WebKit für Safari](https://webkit.org/blog/11312/meet-face-id-and-touch-id-for-the-web/). Für den [Apple Account](https://support.apple.com/de-de/102637) verlangt Apple zertifizierte Schlüssel. Diese Voraussetzung erfüllt PicoKeys nicht.

## Gehäuse drucken

Drucke Unterteil, Deckel und optional den Knopf im Maßstab 100 %. Die 3MF-Dateien enthalten je ein PETG-Profil für den Creality K2 mit 0,4-mm-Düse. Die STL-Dateien enthalten nur die Geometrie.

| Teil | Creality Print | Andere Slicer |
|---|---|---|
| Unterteil mit Schlüsselringösen | [3MF](3D/KEYS_Unterteil_K2_PETG.3mf) | [STL](3D/KEYS_Unterteil.stl) |
| Deckel mit BOOTSEL-Öffnung | [3MF](3D/KEYS_Deckel_K2_PETG.3mf) | [STL](3D/KEYS_Deckel.stl) |
| Optionaler BOOTSEL-Knopf | [3MF](3D/KEYS_BOOTSEL_K2_PETG.3mf) | [STL](3D/KEYS_BOOTSEL.stl) |

Stecke den Knopf von innen in den vorhandenen Deckel. Der breite Rand hält ihn ohne Kleber im zusammengebauten Gehäuse. Prüfe, dass er frei läuft und in Ruhe keinen Druck auf die Taste ausübt.

![Der orangefarbene Knopf sitzt in der BOOTSEL-Öffnung des KEYS-Deckels. CAD-Vorschau.](3D/KEYS_BOOTSEL.png)

[Maße, Druckeinstellungen und Montage](3D/README.md)

## Lizenzen

Crystallwallet UG (haftungsbeschränkt) veröffentlicht den eigenen Programmcode unter [AGPL-3.0-only](LICENSE). Für Gehäuse, Knopf und Vorschauen gilt [CC BY 4.0 mit Namensnennung](3D/README.md#lizenz-und-namensnennung). [Drittanbieter und Lizenztexte](THIRD_PARTY.md)
