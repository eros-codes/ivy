"""Desk Companion main board (rev B) - the single source of truth.

One 2-layer board replaces the two perfboards. Every part, pin, net and position lives here;
make_pcb.py builds the KiCad board from it and check.py checks it.

Coordinates: millimetres, seen from the FRONT (F, the side the ESP32 plugs into), x to the right,
y down. They are the same as the perfboard grid (hole column c, row r = 1.27 + 2.54*c, 1.27 + 2.54*r),
so the ESP32 and its camera land exactly where they were on the perfboard stack.

Sides: "F" = front (towards the face, under the ESP32: only low parts, <= 6 mm),
       "B" = back  (towards the back of the head: the tall parts and the wires).
Heights (h0, h1) are mm above that side's surface.
"""

PROJECT = "desk-companion-board"
REV = "B"

# ------------------------------------------------------------------ rules --
# Conservative rules that every board house can make (most do 0.15/0.15 mm; we stay far above).
RULES = dict(
    board_t=1.6, copper_oz=1,
    track=0.3, clearance=0.3, edge=0.5,      # signal track / any copper gap / copper to board edge
    via_d=1.0, via_drill=0.6,                # via pad / drill (annular ring 0.2)
    min_drill=0.8, min_annular=0.3,
    silk_w=0.15, silk_h=0.8,
)
WIDTH = {  # track width per net (mm); everything else uses RULES["track"]
    "GND": 0.4, "5V": 0.8, "SPK_N": 0.8,
}
# Short fat links drawn before routing, on both layers (the battery current between neighbouring pads).
# VBAT's only other job is the 100k sense resistor, so the router may use a thin track for that.
JUMPERS = [("W8", "W9", 1.0), ("W10", "W11", 1.0), ("W12", "W13", 1.0)]
POWER_NETS = ("GND", "3V3", "5V", "VBAT", "B+")

# board outline (seen from the front)
BX0, BY0, BX1, BY1 = -0.45, 2.30, 31.11, 43.45
CORNER = 1.0

G = 2.54


def g(c, r):
    """perfboard grid hole -> mm"""
    return round(1.27 + G * c, 3), round(1.27 + G * r, 3)


# -------------------------------------------------------------- pad kinds --
# (drill, pad diameter)
PIN = (1.0, 1.6)       # header / socket pins
LEAD = (0.8, 1.6)      # resistor, small diode, TO-92, disc capacitor leads
WIRE = (0.9, 1.6)      # stranded signal wire (up to ~26 AWG)
WIRE_P = (1.1, 2.0)    # stranded power wire (up to 22 AWG)

PARTS = []


class Part:
    def __init__(self, ref, kind, side, value, desc=""):
        self.ref, self.kind, self.side, self.value, self.desc = ref, kind, side, value, desc
        self.pads = []        # dict(num, name, net, x, y, drill, size, shape)
        self.bodies = []      # dict(x0, y0, x1, y1, h0, h1, label, round)
        self.group = None     # wire pad group name
        PARTS.append(self)

    def pad(self, num, name, net, x, y, kind=PIN, shape="circle"):
        self.pads.append(dict(num=str(num), name=name, net=net, x=round(x, 3), y=round(y, 3),
                              drill=kind[0], size=kind[1], shape=shape))
        return self

    def body(self, x0, y0, x1, y1, h0, h1, label="", round_=False):
        self.bodies.append(dict(x0=min(x0, x1), y0=min(y0, y1), x1=max(x0, x1), y1=max(y0, y1),
                                h0=h0, h1=h1, label=label or self.ref, round=round_))
        return self


# ================================================================ FRONT ====
# ESP32-S3-CAM (HW-679) on two 1x8 female sockets, camera side up, camera end towards y = 0.
ESP_LEFT = [("RST", "ESP_RST"), ("TX", "ESP_TX"), ("RX", "ESP_RX"), ("IO19", "I2S_WS"), ("IO20", "I2S_DIN"),
            ("IO0", "ESP_IO0"), ("GND", "GND"), ("3V3", "3V3")]
ESP_RIGHT = [("IO41", "I2C_SDA"), ("IO40", "I2C_SCL"), ("IO39", "TOUCH_HEAD"), ("IO38", "SPK_PWM"),
             ("IO47", "MOT_PWM"), ("IO14", "I2S_BCLK"), ("GND", "GND"), ("5V", "5V")]

x1 = Part("X1", "socket", "F", "1x8 female header 2.54", "ESP32 left row (RST..3V3)")
x2 = Part("X2", "socket", "F", "1x8 female header 2.54", "ESP32 right row (IO41..5V)")
for i in range(8):
    x1.pad(i + 1, *ESP_LEFT[i], *g(1, 8 + i), shape="rect" if i == 0 else "circle")
    x2.pad(i + 1, *ESP_RIGHT[i], *g(10, 8 + i), shape="rect" if i == 0 else "circle")
for p in (x1, x2):
    x = p.pads[0]["x"]
    p.body(x - 1.27, g(0, 8)[1] - 1.27, x + 1.27, g(0, 15)[1] + 1.27, 0, 8.5, "socket 1x8")

esp = Part("U1", "module", "F", "ESP32-S3-CAM (HW-679)", "plugs into X1/X2")
esp.body(1.74, 2.37, 28.74, 42.87, 8.5, 10.1, "ESP32-S3-CAM board")
esp.body(4.98, 12.11, 23.0, 37.69, 10.1, 13.2, "ESP32-S3 module")

# BMI160: header soldered straight into the board, module lies flat, chip up. Same place and the
# same turn as on the perfboard (the firmware's axis mapping depends on it).
BMI_PINS = [("SAO", "3V3"), ("CS", "3V3"), ("SDA", "I2C_SDA"), ("SCL", "I2C_SCL"), ("GND", "GND"),
            ("3V3", "3V3"), ("VIN", None)]
m2 = Part("M2", "bmi", "F", "BMI160 module (GY-BMI160)", "accelerometer/gyro, address 0x69")
for i, (n, net) in enumerate(BMI_PINS):
    m2.pad(i + 1, n, net, *g(8, 8 + i), shape="rect" if i == 0 else "circle")
m2.body(g(8, 0)[0] - 1.27, g(0, 8)[1] - 1.27, g(8, 0)[0] + 1.27, g(0, 14)[1] + 1.27, 0, 2.5, "BMI160 header")
m2.body(g(8, 0)[0] - 11.8, g(0, 11)[1] - 9.0, g(8, 0)[0] + 1.2, g(0, 11)[1] + 9.0, 2.5, 4.1, "BMI160")
m2.body(14.4, 28.6, 16.2, 30.4, 4.1, 5.3, "BMI160 chip")

# ================================================================= BACK ====
# ADS1115 module plugged into a 1x10 female socket (the module's own header pins go into it):
# the module floats 11 mm above the back and the low parts sit under it.
ADS_PINS = [("VDD", "3V3"), ("GND", "GND"), ("SCL", "I2C_SCL"), ("SDA", "I2C_SDA"), ("ADDR", "GND"),
            ("ALRT", None), ("A0", "LDR"), ("A1", "VBAT_SENSE"), ("A2", "TOUCH_BACK"), ("A3", "GND")]
m1 = Part("M1", "ads", "B", "ADS1115 module + 1x10 female header", "16-bit ADC, address 0x48")
for i, (n, net) in enumerate(ADS_PINS):
    m1.pad(i + 1, n, net, *g(1 + i, 1), shape="rect" if i == 0 else "circle")
m1.body(g(1, 1)[0] - 1.27, g(0, 1)[1] - 1.27, g(10, 1)[0] + 1.27, g(0, 1)[1] + 1.27, 0, 11.0, "socket 1x10")
m1.body(15.24 - 14.15, g(0, 1)[1] - 1.3, 15.24 + 14.15, g(0, 1)[1] + 16.7, 11.0, 12.6, "ADS1115")
m1.body(13.7, 9.0, 16.8, 12.1, 12.6, 13.8, "ADS1115 chip")
ADS_FREE = 10.5          # parts under the ADS1115 must stay below this


def resistor(ref, value, net1, net2, x, y, dx=0.0, dy=G, desc=""):
    """standing resistor (0207, 1/4 W): body over pin 1, pitch 2.54"""
    p = Part(ref, "res", "B", value, desc)
    p.pad(1, "1", net1, x, y, LEAD).pad(2, "2", net2, x + dx, y + dy, LEAD)
    p.body(x - 1.3, y - 1.3, x + 1.3, y + 1.3, 0.8, 8.8, ref, round_=True)
    return p


def diode_v(ref, value, k_net, a_net, x, y, dx=0.0, dy=G, pitch_kind=LEAD, body_d=2.0, desc=""):
    """standing diode: body over the cathode (band up)"""
    p = Part(ref, "diode", "B", value, desc)
    p.pad(1, "K", k_net, x, y, pitch_kind, shape="rect").pad(2, "A", a_net, x + dx, y + dy, pitch_kind)
    r = body_d / 2
    p.body(x - r, y - r, x + r, y + r, 0.8, 7.0, ref, round_=True)
    return p


def to92(ref, value, pins, x, y, horizontal=True, desc=""):
    p = Part(ref, "to92", "B", value, desc)
    for i, (n, net) in enumerate(pins):
        px, py = (x + i * G, y) if horizontal else (x, y + i * G)
        p.pad(i + 1, n, net, px, py, LEAD)
    if horizontal:
        p.body(x - 0.2, y - 2.6, x + 2 * G + 0.2, y + 1.6, 2.0, 7.0, ref)
    else:
        p.body(x - 2.6, y - 0.2, x + 1.6, y + 2 * G + 0.2, 2.0, 7.0, ref)
    return p


def wires(group, items, kind=WIRE):
    """a group of wire pads: items = [(label, net, x, y)]"""
    out = []
    for i, (label, net, x, y) in enumerate(items):
        p = Part("W%d" % (len([q for q in PARTS if q.kind == "wire"]) + 1), "wire", "B", label, group)
        p.group = group
        p.pad(1, label, net, x, y, kind, shape="rect" if i == 0 else "circle")
        out.append(p)
    return out


# ---- placement ------------------------------------------------------------
# under the ADS1115 (zone y 5..20): motor + speaker drivers' small parts, LDR and battery dividers
r4 = resistor("R4", "10k", "LDR", "GND", 19.05, 9.64, dy=-G, desc="LDR divider (to GND)")
r6 = resistor("R6", "100k", "VBAT_SENSE", "GND", 21.59, 7.1, desc="battery divider bottom")
c3 = Part("C3", "cap", "B", "10nF", "optional: steadies the battery reading")
c3.pad(1, "1", "VBAT_SENSE", 24.13, 7.1, LEAD).pad(2, "2", "GND", 24.13, 9.64, LEAD)
c3.body(23.2, 6.2, 25.1, 10.5, 0.5, 6.0, "C3")
d2 = diode_v("D2", "1N4148", "3V3", "MOT_N", 26.67, 10.16, dy=G, desc="motor flyback")
q1 = to92("Q1", "2N3904", [("E", "GND"), ("B", "BASE"), ("C", "MOT_N")], 19.05, 14.6,
          desc="vibration motor switch (flat face towards the ADS1115 pins)")
r3 = resistor("R3", "1k", "MOT_PWM", "BASE", 24.13, 18.4, dx=-G, dy=0, desc="motor transistor base")
r1 = resistor("R1", "100R", "SPK_PWM", "GATE", 15.24, 18.4, dx=-G, dy=0, desc="gate resistor")
r2 = resistor("R2", "10k", "GATE", "GND", 12.7, 15.0, dy=-G, desc="gate pull-down")
r5 = resistor("R5", "100k", "VBAT", "VBAT_SENSE", 16.51, 7.1, desc="battery divider top")
r7 = resistor("R7", "10k", "ESP_RX", "3V3", 7.0, 18.4, dx=0, dy=-G, desc="RX pull-up")
# speaker driver: IRLZ44N standing up (too tall for under the ADS1115)
q2 = Part("Q2", "to220", "B", "IRLZ44N", "speaker switch, standing, metal tab towards the board centre")
for i, (n, net) in enumerate([("G", "GATE"), ("D", "SPK_N"), ("S", "GND")]):
    q2.pad(i + 1, n, net, 17.0, 30.48 + i * G, (1.1, 1.9), shape="rect" if i == 0 else "oval")
q2.body(17.0 - 1.37, 30.48 - 2.58, 17.0 + 3.27, 30.48 + 2 * G + 2.58, 2.0, 18.0, "IRLZ44N")
d1 = diode_v("D1", "1N5819", "5V", "SPK_N", 6.35, 39.62, dx=3.81, dy=0, pitch_kind=(1.0, 1.8), body_d=2.8,
             desc="speaker flyback (Schottky), right at the speaker pads")

c1 = Part("C1", "ecap", "B", "470uF >=10V (D10)", "5 V reservoir for the speaker peaks")
c1.pad(1, "+", "5V", 7.5, 33.6, (1.0, 2.0), shape="rect").pad(2, "-", "GND", 12.5, 33.6, (1.0, 2.0))
c1.body(10.0 - 5.0, 33.6 - 5.0, 10.0 + 5.0, 33.6 + 5.0, 0.3, 13.3, "470uF", round_=True)
c2 = Part("C2", "cap", "F", "10nF", "ESP32 5 V pin (front, under the ESP32: bend it flat)")
c2.pad(1, "1", "5V", 24.13, 39.37, LEAD).pad(2, "2", "GND", 24.13, 36.83, LEAD)
c2.body(23.2, 36.0, 25.1, 40.2, 0.3, 3.0, "C2")

sw1 = Part("SW1", "button", "B", "BOOT (6x6 tact)", "hold while tapping RESET to upload")
sw2 = Part("SW2", "button", "B", "RESET (6x6 tact)", "")
for sw, cx, net in ((sw1, 8.3, "ESP_IO0"), (sw2, 15.3, "ESP_RST")):
    # pins 4.5 apart across the switch (x), 6.5 apart along it (y, those two are joined inside)
    sw.pad(1, "1", net, cx - 2.25, 24.3 - 3.25, (1.1, 2.0)).pad(1, "1", net, cx - 2.25, 24.3 + 3.25, (1.1, 2.0))
    sw.pad(2, "2", "GND", cx + 2.25, 24.3 - 3.25, (1.1, 2.0)).pad(2, "2", "GND", cx + 2.25, 24.3 + 3.25, (1.1, 2.0))
    sw.body(cx - 3.0, 24.3 - 3.0, cx + 3.0, 24.3 + 3.0, 0, 5.0, sw.ref)

# ---- wire pads ------------------------------------------------------------
L = 0.67          # left edge column   (head: bottom)
R = 29.81         # right edge column  (head: top)
BOT = 41.91       # bottom edge row    (head: left side)


def ys(k0, n):
    return [2.54 * (k0 + i) for i in range(n)]


wires("DS3231", [(lab, net, 1.27, y) for (lab, net), y in zip(
    [("GND", "GND"), ("VCC", "3V3"), ("SDA", "I2C_SDA"), ("SCL", "I2C_SCL")], ys(2, 4))])
wires("PROG", [(lab, net, 1.27, y) for (lab, net), y in zip(
    [("GND", "GND"), ("RX", "ESP_RX"), ("TX", "ESP_TX")], ys(6, 3))])
wires("POWER", [(lab, net, 1.05, y) for (lab, net), y in zip(
    [("BOOST IN+", "VBAT"), ("SW-b", "VBAT"), ("SW-a", "B+"), ("BAT+", "B+"), ("GND", "GND"), ("GND", "GND"),
     ("BOOST OUT+", "5V")], ys(9, 7))], WIRE_P)
wires("SPEAKER", [("SPK+", "5V", 5.08, BOT), ("SPK-", "SPK_N", 7.62, BOT)], WIRE_P)
wires("MIC", [(lab, net, x, BOT) for (lab, net), x in zip(
    [("WS", "I2S_WS"), ("SD", "I2S_DIN"), ("GND", "GND"), ("VDD", "3V3"), ("SCK", "I2S_BCLK")],
    [15.24, 17.78, 20.32, 22.86, 25.40])])
wires("LDR", [("LDR", "LDR", R, 5.08), ("3V3", "3V3", R, 7.62)])
wires("MOTOR", [("M+", "3V3", R, 10.16), ("M-", "MOT_N", R, 12.70)])
wires("TOUCH BACK", [(lab, net, R, y) for (lab, net), y in zip(
    [("OUT", "TOUCH_BACK"), ("VCC", "3V3"), ("GND", "GND")], ys(6, 3))])
wires("OLED", [(lab, net, R, y) for (lab, net), y in zip(
    [("SDA", "I2C_SDA"), ("SCL", "I2C_SCL"), ("VCC", "3V3"), ("GND", "GND")], ys(9, 4))])
wires("TOUCH HEAD", [(lab, net, R, y) for (lab, net), y in zip(
    [("OUT", "TOUCH_HEAD"), ("VCC", "3V3"), ("GND", "GND")], ys(13, 3))])


def nets():
    out = {}
    for p in PARTS:
        for pd in p.pads:
            if pd["net"]:
                out.setdefault(pd["net"], []).append((p.ref, pd["num"]))
    return out


if __name__ == "__main__":
    for n, c in sorted(nets().items()):
        print("%-11s %2d  %s" % (n, len(c), " ".join("%s.%s" % x for x in c)))
    print(len(nets()), "nets,", len(PARTS), "parts,", sum(len(p.pads) for p in PARTS), "pads")
