# KEYS enclosure for Raspberry Pi Pico 2

[Deutsch](README.md) · **English**

![CAD rendering of the orange plunger fitted to the opening next to the BOOT engraving](KEYS_BOOTSEL.png)

**Already printed the KEYS lid?** You only need the [BOOTSEL plunger for Creality K2](KEYS_BOOTSEL_K2_PETG.3mf) or the [STL file](KEYS_BOOTSEL.stl). The plunger fits the existing opening in the CAD model. The lid design is unchanged.

## Print files

| Part | Creality Print · K2 with PETG | Geometry only | Overall dimensions in mm |
|---|---|---|---|
| Base with two key ring loops | [3MF](KEYS_Unterteil_K2_PETG.3mf) | [STL](KEYS_Unterteil.stl) | 67.20 × 26.40 × 16.00 |
| Lid with lock and lettering | [3MF](KEYS_Deckel_K2_PETG.3mf) | [STL](KEYS_Deckel.stl) | 56.40 × 26.40 × 6.08 |
| Optional BOOTSEL plunger | [3MF](KEYS_BOOTSEL_K2_PETG.3mf) | [STL](KEYS_BOOTSEL.stl) | Ø 6.60 × 4.64 |

Print one base and one lid. The optional plunger lets you press BOOTSEL with a fingertip. On GitHub, open the file and select **Download raw file**. You can rotate the STL models in the GitHub viewer.

![CAD rendering of the base with key ring loops on the left and the lid with the BOOTSEL opening on the right](KEYS.png)

## Profiles and orientation

The 3MF projects contain separate PETG profiles for Creality Print 7.3 and a K2 with a 0.4 mm nozzle. For a different printer, import the STL files in millimeters at 100% scale and use your own printer and filament profiles.

| Setting | Base | Lid | Plunger |
|---|---|---|---|
| Bed orientation | Bottom down, cavity facing up | Engraving down | Wide flange down |
| Layer height | 0.12 mm | 0.20 mm | 0.12 mm from layer 2 |
| Wall loops | 4 | 2 | 3 |
| Infill | 25% grid | 100% aligned rectilinear | 100% rectilinear |
| Supports | Off | Off | Off |

The lid profile is intended for clear PETG. A textured plate can leave a frosted finish. The plunger uses a 0.20 mm first layer and a 3 mm brim. Remove the brim completely. **Keep the 6.60 mm diameter, 0.92 mm thick flange.** It holds the plunger in the lid. Check your filament temperatures and preview the layers before printing.

## Assembly

<img src="KEYS_BOOTSEL_detail.png" width="170" alt="Plunger in print orientation with the wide flange on the bottom and the rounded stem pointing up">

1. Unplug the Pico. Clear any print debris from the screw holes, USB cutout and BOOTSEL opening.
2. Place the Pico 2 in the base with the USB connector toward the open end and the header pins pointing down. Align the four mounting holes with the posts.
3. **Insert the plunger from inside the lid.** The narrow rounded end goes through the round hole beside **BOOT**. The wide flange stays inside with its flat face toward the board. The plunger must slide freely. Do not glue it in place.
4. Hold the stem while fitting the lid. Make sure the flange sits directly over the switch. Gently tighten [four M2 × 12 mm countersunk screws](https://fechtner-modellbau.de/Senkkopfschrauben-mit-Innen-6kant-DIN7991-Stahl-M2x12/13401) in a diagonal pattern. If the lid sits unevenly or the board bows, stop and check the fit.
5. Press and release the button several times while the Pico is unplugged. The switch must return after each press. A little free play when you tilt the enclosure is normal. If the button stays down or the **RP2350** drive appears when you connect the Pico without pressing BOOTSEL, unplug the board. Remove the plunger and check for burrs or insufficient clearance.

## Dimensions and fit checks

| Feature | Nominal dimension |
|---|---|
| Lid bore and stem | Ø 4.40 mm and Ø 3.80 mm, leaving 0.30 mm clearance per side |
| Stem above flange | 3.72 mm with a 0.48 mm edge radius |
| Gap between the released switch and the inside of the lid | About 1.30 mm at nominal board height |
| Free vertical play after assembly | About 0.38 mm at nominal board height |
| Height above the lid when resting on the switch | About 0.94 mm |

The fit check used [Raspberry Pi’s official Pico 2 with headers STEP model](https://pip.raspberrypi.com/categories/1264-raspberry-pi-pico-2-h). The bore aligns with the switch center. The plunger cleared the surrounding geometry in 80 simulated positions covering different board heights, lateral offsets up to 0.25 mm and an assumed switch travel of 0.25 mm. The travel value is a test assumption. A physical print still needs to be checked for free movement and reliable switch return.

The plunger STL and 3MF contain the same closed solid with 2,880 triangles. The [OpenSCAD source](KEYS_BOOTSEL.scad) lets you adjust the fit. If the stem binds, decrease only its diameter (`schaft_d`). If the switch is pressed at rest, check board seating first and then the flange thickness (`bund_h`).

## License and attribution

The models, OpenSCAD file, print projects and rendered previews are licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The [license text](LICENSE.txt) is included. You can use the following attribution and add a description of any changes you make.

> KEYS enclosure and BOOTSEL plunger for Raspberry Pi Pico 2, Crystallwallet UG (haftungsbeschränkt), [PicoKeys](https://github.com/Crystallwallet-UG-haftungsbeschrankt/PicoKeys/tree/main/3D), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

[Back to the parts list and setup guide](../README.en.md)
