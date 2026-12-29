// KEYS · BOOTSEL-Knopf für den Pico-2-Deckel mit 4,40-mm-Bohrung
// Crystallwallet UG (haftungsbeschränkt) · CC BY 4.0 · siehe LICENSE.txt
// Alle Maße in mm. Breite, flache Seite auf das Druckbett legen.

schaft_d = 3.80;
bund_d = 6.60;
bund_h = 0.92;
schaft_h = 3.72;       // ab Oberkante des Bundes
rundung = 0.48;        // Außenkante der Fingerfläche
fase_unten = 0.18;
fase_oben = 0.12;

rs = schaft_d / 2;
rb = bund_d / 2;
h = bund_h + schaft_h;
assert(rb - fase_oben > 2.2 && rs < 2.2);
assert(rundung > 0 && rundung < min(rs, schaft_h));
assert(bund_h > fase_unten + fase_oben);

rotate_extrude($fn=96, convexity=4)
    polygon(concat(
        [[0, 0],
         [rb - fase_unten, 0],
         [rb, fase_unten],
         [rb, bund_h - fase_oben],
         [rb - fase_oben, bund_h],
         [rs, bund_h]],
        [for (a=[0:10:90])
            [rs - rundung + rundung * cos(a),
             h - rundung + rundung * sin(a)]],
        [[0, h]]
    ));
