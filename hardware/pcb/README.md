# Ivy main board (PCB, rev B)

One two-layer board in place of the two perfboards. The ESP32-S3-CAM board plugs into the front, and all the other parts and wires are on the back. The ESP and its camera sit exactly where they were on the perfboard, so the body doesn't change.

| Front (face side) | Back |
|---|---|
| ![front](fab/board-front.png) | ![back](fab/board-back.png) |

- Size: **31.6 × 41.2 mm**, two layers, 1.6 mm thick, 1 oz copper
- Smallest track and gap 0.3 mm, smallest hole 0.6 mm (any board house can make it)
- 5V and speaker tracks are 0.8 mm, everything else 0.3 mm. Ground (GND) is a copper pour on both layers.

## Ordering

1. Give `fab/desk-companion-board-gerbers.zip` to the board house as it is (the gerbers and drill files are inside).
2. Settings: 2 layers, 1.6 mm, 1 oz, any colour, HASL. Everything else default.
3. Before ordering, print `fab/print-1to1-back-then-front.pdf` at **100% scale** and lay the parts on it to make sure the pins fit. Page one is the back of the board, page two the front.

## Parts

Full list: `fab/bom.csv`

| Part | Value | Side | Note |
|---|---|---|---|
| X1, X2 | 1×8 female header | front | the ESP32 plugs into them |
| M2 | BMI160 module | front | under the ESP, chip facing up |
| C2 | 10nF | front | optional |
| M1 | ADS1115 module + 1×10 female header | back | sits above the other small parts |
| R2, R4, R7 | 10k | back | |
| R5, R6 | 100k | back | battery voltage divider |
| R3 | 1k | back | motor transistor base |
| R1 | 100Ω | back | speaker MOSFET gate |
| C3 | 10nF | back | optional |
| C1 | 470µF, at least 10V | back | + mark on the board |
| D1 | 1N5819 | back | the stripe on the diode is the K side |
| D2 | 1N4148 | back | the stripe on the diode is the K side |
| Q1 | 2N3904 | back | flat face towards the ADS1115 pins |
| Q2 | IRLZ44N | back | standing, metal tab towards the board centre |
| SW1, SW2 | 6×6 tact switch | back | BOOT and RESET |

## Soldering order

1. **Back, the parts under the ADS1115:** the resistors, D2, C3 and Q1. Trim the leads and keep the parts flat and close to the board. The ADS1115 module sits about 11 mm above them, and nothing may be taller than 10.5 mm.
2. **Back, the rest:** the 1×10 header for the ADS1115, the buttons, Q2, D1 and C1.
3. **Front:** the X1 and X2 headers, the BMI160 module and C2. Nothing on this side may be taller than 6 mm, because the ESP sits over it.
4. **Wires** are soldered from the back. Every pad's name is printed on the board. The power pads (IN+, SW, BAT+, GND, OUT+) are bigger, and their names are only on the back.
5. Test everything first (the boot report should have no `NOT FOUND`). Then put **hot glue** over the wire joints at the board's edge so they don't break when the robot moves.

| Wire group | Pads |
|---|---|
| Power (boost / switch / battery) | boost IN+, both sides of the switch, BAT+, two GND, boost OUT+ |
| DS3231 | GND, VCC, SDA, SCL |
| PROG (programming) | GND, RX, TX |
| LDR | LDR, 3V3 |
| Vibration motor | M+, M− |
| Back touch | OUT, VCC, GND |
| OLED | SDA, SCL, VCC, GND |
| Head touch | HEAD (output), VCC, GND |
| INMP441 microphone | WS, SD, GND, V+, SCK |
| Speaker | SPK+, SPK− |

## Rebuilding the files

The reference is `desk-companion-board.kicad_pcb` itself; it opens in KiCad 7 or newer. Every part, pin, net and position is defined in `gen/design.py`, and the other scripts build the board from it:

```bash
cd gen
FREEROUTING=/path/to/freerouting-1.9.0.jar PASSES=60 python3 make_pcb.py   # placement + routing + GND pour
python3 maze.py          # finishes the connections Freerouting missed and fixes clearance conflicts
python3 silk.py          # silkscreen text
python3 drc.py -v        # no unconnected or clearance items may remain
python3 verify_pads.py   # the board's pads must match design.py
python3 make_fab.py      # gerbers, drill files, 1:1 PDF, BOM and pictures in ../fab
```

Needs: KiCad's `pcbnew` Python module, `kicad-cli`, Java for Freerouting (version 1.9 under `xvfb-run`), and `numpy`, `scipy`, `matplotlib` and `Pillow`. Routing again may come out slightly different, so if you haven't changed `design.py`, use the board file as it is.

The warnings left in DRC are expected: silkscreen overlapping pads (clipped automatically in the gerbers), four ground pads joined to the pour by a single spoke (easier to solder), and `lib_footprint_issues` (the footprints are made by the script, not taken from a library).
