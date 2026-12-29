# KEYS · Gehäuse für den Raspberry Pi Pico 2

**Deutsch** · [English](README.en.md)

![Gehäuseansicht mit dem orangefarbenen Knopf in der Öffnung neben der Gravur BOOT](KEYS_BOOTSEL.png)

**Du hast schon einen KEYS-Deckel?** Drucke nur den [BOOTSEL-Knopf für Creality K2](KEYS_BOOTSEL_K2_PETG.3mf) oder verwende die [STL-Datei](KEYS_BOOTSEL.stl). Der Knopf passt nach den CAD-Maßen in die vorhandene Öffnung. Der Deckel bleibt unverändert.

## Druckdateien

| Teil | Creality Print · K2 mit PETG | Neutrale Geometrie | Außenmaße in mm |
|---|---|---|---|
| Unterteil mit zwei Ösen | [3MF](KEYS_Unterteil_K2_PETG.3mf) | [STL](KEYS_Unterteil.stl) | 67,20 × 26,40 × 16,00 |
| Deckel mit Schloss und Schriftzug | [3MF](KEYS_Deckel_K2_PETG.3mf) | [STL](KEYS_Deckel.stl) | 56,40 × 26,40 × 6,08 |
| BOOTSEL-Knopf, optional | [3MF](KEYS_BOOTSEL_K2_PETG.3mf) | [STL](KEYS_BOOTSEL.stl) | Ø 6,60 × 4,64 |

Für ein Gehäuse brauchst du ein Unterteil und einen Deckel. Der Knopf erleichtert das Drücken mit der Fingerkuppe. Auf GitHub öffnest du die gewünschte Datei und wählst **Download raw file**. Die STL-Dateien lassen sich im GitHub-Viewer drehen.

![CAD-Ansicht beider Gehäuseteile. Links das Unterteil mit Schlüsselringösen, rechts der Deckel mit der BOOTSEL-Öffnung.](KEYS.png)

## Profile und Ausrichtung

Die 3MF-Projekte enthalten getrennte Profile für Creality Print 7.3, den K2 mit 0,4-mm-Düse und PETG. Für einen anderen Drucker lade die STL-Dateien bei 100 % Maßstab in Millimetern und verwende dein eigenes Drucker- und Filamentprofil.

| Einstellung | Unterteil | Deckel | Knopf |
|---|---|---|---|
| Auflagefläche | Boden, Innenraum nach oben | Gravur nach unten | Breiter Rand nach unten |
| Schichthöhe | 0,12 mm | 0,20 mm | 0,12 mm ab Schicht 2 |
| Wandlinien | 4 | 2 | 3 |
| Füllung | 25 % Gitter | 100 % parallel ausgerichtet | 100 % geradlinig |
| Stützstrukturen | Aus | Aus | Aus |

Das Deckelprofil ist für transparentes PETG ausgelegt. Eine strukturierte Platte kann die Oberfläche matt machen. Der Knopf beginnt mit einer 0,20-mm-Schicht und einem 3 mm breiten Haftkragen (Brim). Entferne den Haftkragen vollständig. Der **6,60 mm breite, 0,92 mm dicke Halterand** gehört zum Knopf und bleibt dran. Prüfe vor dem Druck die Materialtemperaturen und die Schichtvorschau.

## Montage

<img src="KEYS_BOOTSEL_detail.png" width="170" alt="Knopf in Druckposition. Der breite Halterand ist unten, der abgerundete Schaft zeigt nach oben.">

1. Ziehe den Pico ab. Entferne lose Druckreste aus den Schraubenlöchern, der USB-Aussparung und der BOOTSEL-Öffnung.
2. Lege den Pico 2 mit der USB-Buchse zum offenen Ende in das Unterteil. Die Stiftleisten zeigen nach unten. Die Befestigungslöcher liegen über den vier Aufnahmen.
3. **Stecke den Knopf von innen in den Deckel.** Das schmale, abgerundete Ende zeigt durch das runde Loch neben **BOOT** nach außen. Der breite Rand bleibt innen und liegt mit seiner flachen Seite zur Platine. Der Knopf muss frei gleiten. Verwende keinen Kleber.
4. Halte den Knopf beim Aufsetzen am Schaft fest. Prüfe, dass er genau über dem Taster sitzt. Ziehe [vier Senkkopfschrauben M2 × 12 mm](https://fechtner-modellbau.de/Senkkopfschrauben-mit-Innen-6kant-DIN7991-Stahl-M2x12/13401) über Kreuz leicht an. Wenn der Deckel absteht oder sich die Platine biegt, prüfe zuerst die Passung.
5. Drücke den Knopf bei ausgestecktem Pico mehrmals und lasse ihn los. Die Taste muss nach jedem Druck zurückkehren. Bei leichtem Kippen darf der Knopf etwas Spiel haben. Bleibt die Taste gedrückt oder erscheint beim Einstecken ohne Tastendruck das Laufwerk **RP2350**, ziehe den Pico ab. Entferne den Knopf und prüfe auf Grate oder zu wenig Spiel.

## Maße und Passprüfung

| Merkmal | Nennmaß |
|---|---|
| Deckelbohrung und Schaft | Ø 4,40 mm und Ø 3,80 mm, damit 0,30 mm Spiel je Seite |
| Schaft über dem Halterand | 3,72 mm, Kantenradius 0,48 mm |
| Abstand zwischen ungedrücktem Taster und Deckelinnenseite | rund 1,30 mm bei nomineller Platinenlage |
| Freies Höhenspiel nach Einbau | rund 0,38 mm bei nomineller Platinenlage |
| Überstand über der Deckeloberfläche bei Kontakt mit dem Taster | rund 0,94 mm |

Die Prüfung verwendet das [STEP-Modell des Pico 2 mit Stiftleisten von Raspberry Pi](https://pip.raspberrypi.com/categories/1264-raspberry-pi-pico-2-h). Die Bohrung liegt auf der Tasterachse. In 80 digitalen Prüflagen mit verschiedenen Platinenhöhen, seitlichen Versätzen bis 0,25 mm und einem angenommenen Tastweg von 0,25 mm blieb die Bewegung frei. Der Tastweg ist eine Prüfannahme. Ein gedrucktes Exemplar muss noch auf Leichtgängigkeit und Rückstellung geprüft werden.

STL und 3MF des Knopfs enthalten dasselbe geschlossene Modell mit 2.880 Dreiecken. Zum Anpassen steht die [OpenSCAD-Datei](KEYS_BOOTSEL.scad) bereit. Bei zu engem Sitz verringere nur den Schaftdurchmesser. Bleibt die Taste in Ruhe belastet, überprüfe zuerst die Platinenlage und bei Bedarf die Dicke des Halterands.

## Lizenz und Namensnennung

Die Modelle einschließlich OpenSCAD-Datei, Druckprojekte und gerenderten Vorschauen stehen unter [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/deed.de). Der [Lizenztext](LICENSE.txt) liegt bei. Für die Namensnennung kannst du folgenden Text verwenden und bei Bearbeitungen deine Änderungen ergänzen.

> KEYS – Gehäuse und BOOTSEL-Knopf für den Raspberry Pi Pico 2, Crystallwallet UG (haftungsbeschränkt), [PicoKeys](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/tree/main/3D), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

[Zur Teileliste und Einrichtung](../README.md)
