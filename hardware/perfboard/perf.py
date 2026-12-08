"""Double-sided dotted perfboard for the Desk Robot — the single source of truth.

Every part, pin, net, body (with height) and wire lives here. `python3 perf.py` places the
movable parts, routes every net on both sides of the board, checks the result and writes
`board.json` for the 3D viewer.

Coordinates: holes (x, y) on the 2.54 mm grid, x to the right and y downwards, both as seen
from side A (the ESP side, camera up). Side B is the other face; seen from side B everything
is mirrored left-right. Heights (z) are in mm above that side's surface.

Sources of the sizes (looked up, not measured — see SIZES at the bottom).
"""
import heapq
import json
import math
import random
import sys

P = 2.54  # pitch, mm

# --------------------------------------------------------------- the nets ----
GND, V33, V5 = "GND", "3V3", "5V"
NET_COLOR = {
    GND: "#5c5f66", V33: "#e8a33c", V5: "#d83b3b", "B+": "#b02a2a", "VBAT": "#ff6f61",
    "I2C_SDA": "#3d7be0", "I2C_SCL": "#26b6c9", "SPK_PWM": "#9b59d0", "GATE": "#b48ae6",
    "SPK_N": "#7a3fb0", "MOT_PWM": "#2fa36b", "BASE": "#6fd0a0", "MOT_N": "#1d7a4d",
    "VBAT_SENSE": "#ff9f8a", "LDR": "#f2d64b", "TOUCH_BACK": "#d6d63a", "TOUCH_HEAD": "#a3c93a",
    "I2S_BCLK": "#e06fb0", "I2S_WS": "#c94a8f", "I2S_DIN": "#f19ad0",
    "ESP_RST": "#8a8a8a", "ESP_TX": "#5f8fa8", "ESP_RX": "#7fb0c8", "ESP_IO0": "#a0a0a0",
}


class Part:
    def __init__(self, ref, kind, side, title, value=""):
        self.ref, self.kind, self.side, self.title, self.value = ref, kind, side, title, value
        self.pins = []    # dict(name, x, y, net)
        self.bodies = []  # dict(x0, y0, x1, y1, z0, z1, shape, color, label)
        self.groups = []  # lists of pin names connected inside the part
        self.note = ""

    def pin(self, name, x, y, net):
        self.pins.append(dict(name=name, x=x, y=y, net=net))

    def body(self, x0, y0, x1, y1, z0, z1, shape="box", color="#2b6cb0", label="", top=None):
        self.bodies.append(dict(x0=min(x0, x1), y0=min(y0, y1), x1=max(x0, x1), y1=max(y0, y1),
                                z0=z0, z1=z1, shape=shape, color=color, label=label, top=top))


# ---------------------------------------------------------- part makers ------
def esp(ox=0, oy=0):
    """ESP32-S3-CAM (HW-679) on two 1x8 female sockets, camera side up (side A).
    Rows 0.9" (22.86 mm = 9 holes) apart, board 27 x 40.5 mm. Pin order from the camera side,
    ribbon (FPC) end up: left RST TX RX 19 20 0 GND 3V3, right 41 40 39 38 47 14 GND VCC.
    The pins sit at the 5 V end of the board (like the ESP32-CAM): ~3.5 mm of board past the
    3V3/VCC pins, the rest (~19 mm, with the camera) past the RST/IO41 end."""
    p = Part("U1", "esp", "A", "ESP32-S3-CAM (HW-679)")
    left = [("RST", "ESP_RST"), ("TX", "ESP_TX"), ("RX", "ESP_RX"), ("IO19", "I2S_WS"), ("IO20", "I2S_DIN"),
            ("IO0", "ESP_IO0"), ("GND", GND), ("3V3", V33)]
    right = [("IO41", "I2C_SDA"), ("IO40", "I2C_SCL"), ("IO39", "TOUCH_HEAD"), ("IO38", "SPK_PWM"),
             ("IO47", "MOT_PWM"), ("IO14", "I2S_BCLK"), ("GND2", GND), ("VCC", V5)]
    for i, (n, net) in enumerate(left):
        p.pin(n, ox + 1, oy + i, net)
    for i, (n, net) in enumerate(right):
        p.pin(n, ox + 10, oy + i, net)
    p.groups.append(["GND", "GND2"])  # joined on the ESP board itself
    for x in (ox + 1, ox + 10):
        p.body(x - 0.5, oy - 0.5, x + 0.5, oy + 7.5, 0, 8.5, color="#222", label="socket 1x8")
    w = 27.0 / P
    cx = ox + 5.5
    yb = oy + 7 + 3.5 / P
    yt = yb - 40.5 / P
    p.body(cx - w / 2, yt, cx + w / 2, yb, 8.5, 10.1, color="#1e3a5f", label="ESP32-S3-CAM", top=True)
    # whatever hangs under the ESP board (pin stubs, SD slot): keep 2 mm free under it
    p.body(cx - w / 2 + 0.4, yt + 0.4, cx + w / 2 - 0.4, yb - 0.4, 6.5, 8.5, color="#1e3a5f",
           label="(2 mm kept free under the ESP)", top=False)
    p.body(cx - 8.5 / P / 2, yt + 0.6, cx + 8.5 / P / 2, yt + 0.6 + 8.5 / P, 10.1, 15.0, shape="cam", color="#111",
           label="camera")
    p.body(cx - 18 / P / 2, yt + 0.6 + 9.5 / P, cx + 18 / P / 2, yt + 0.6 + 9.5 / P + 25.5 / P, 10.1, 13.2,
           color="#8a8f98", label="ESP32-S3 module")
    return p


def ads(x, y0, flip=False, side="B", dirx=-1, standoff=8.5):
    """ADS1115 module, 28.3 x 18 mm, 10 pins along the long edge (the pin row is ~1.3 mm in from
    that edge). `standoff`: 8.5 on a female socket, 2.5 on a plain male header."""
    p = Part("M1", "ads", side, "ADS1115")
    names = [("VDD", V33), ("GND", GND), ("SCL", "I2C_SCL"), ("SDA", "I2C_SDA"), ("ADDR", GND), ("ALRT", None),
             ("A0", "LDR"), ("A1", "VBAT_SENSE"), ("A2", "TOUCH_BACK"), ("A3", GND)]
    if flip:
        names = names[::-1]
    for i, (n, net) in enumerate(names):
        p.pin(n, x, y0 + i, net)
    p.body(x - 0.5, y0 - 0.5, x + 0.5, y0 + 9.5, 0, standoff, color="#222",
           label="socket 1x10" if standoff > 5 else "header spacer")
    ext = 28.3 / P
    y_mid = y0 + 4.5
    xa = x - dirx * 1.3 / P
    p.body(xa, y_mid - ext / 2, xa + dirx * 18.0 / P, y_mid + ext / 2, standoff, standoff + 1.6, color="#1f5fbf",
           label="ADS1115", top=True)
    p.body(xa + dirx * 6 / P, y_mid - 2 / P, xa + dirx * 10 / P, y_mid + 2 / P, standoff + 1.6, standoff + 2.8,
           color="#111", label="ADS1115 chip")
    return p


def bmi(x, y0, side="B", dirx=-1):
    """GY-BMI160, 13 x 18 mm, 7 pins along the 18 mm edge, on a short male header so it sits low
    (2.5 mm above the board)."""
    p = Part("M2", "bmi", side, "BMI160")
    names = [("VIN", None), ("3V3", V33), ("GND", GND), ("SCL", "I2C_SCL"), ("SDA", "I2C_SDA"), ("CS", V33),
             ("SAO", V33)]
    for i, (n, net) in enumerate(names):
        p.pin(n, x, y0 + i, net)
    p.body(x - 0.5, y0 - 0.5, x + 0.5, y0 + 6.5, 0, 2.5, color="#222", label="header spacer")
    ext = 18.0 / P
    y_mid = y0 + 3
    xa = x - dirx * 1.2 / P
    p.body(xa, y_mid - ext / 2, xa + dirx * 13.0 / P, y_mid + ext / 2, 2.5, 4.1, color="#6b2fa0",
           label="BMI160", top=True)
    return p


def res_flat(ref, side, x, y, horiz, nets, value, span=4):
    """1/4 W resistor lying flat (body 6.3 x 2.3 mm), leads `span` holes apart."""
    p = Part(ref, "res", side, "R " + value, value)
    dx, dy = (span, 0) if horiz else (0, span)
    p.pin("1", x, y, nets[0])
    p.pin("2", x + dx, y + dy, nets[1])
    r = 2.3 / P / 2
    if horiz:
        p.body(x + 0.65, y - r, x + span - 0.65, y + r, 0, 2.3, shape="cylx", color="#d9c9a3", label=value)
    else:
        p.body(x - r, y + 0.65, x + r, y + span - 0.65, 0, 2.3, shape="cyly", color="#d9c9a3", label=value)
    return p


def res_up(ref, side, x, y, horiz, nets, value):
    """Resistor standing up (hairpin): leads in neighbouring holes, body over pin 1, ~9 mm tall."""
    p = Part(ref, "res", side, "R " + value, value)
    dx, dy = (1, 0) if horiz else (0, 1)
    p.pin("1", x, y, nets[0])
    p.pin("2", x + dx, y + dy, nets[1])
    r = 2.3 / P / 2
    p.body(x - r, y - r, x + r, y + r, 0.5, 9.0, shape="cylz", color="#d9c9a3", label=value)
    return p


def diode_up(ref, side, x, y, horiz, anode_net, cathode_net, value, dia, length):
    """Diode standing up (hairpin): cathode (the ring) up at pin K, which is in the body's hole."""
    p = Part(ref, "diode", side, value, value)
    dx, dy = (1, 0) if horiz else (0, 1)
    p.pin("K", x, y, cathode_net)
    p.pin("A", x + dx, y + dy, anode_net)
    r = dia / P / 2
    p.body(x - r, y - r, x + r, y + r, 0.5, 0.5 + length, shape="cylz", color="#202020", label=value)
    return p


def diode_flat(ref, side, x, y, horiz, anode_net, cathode_net, value, dia, length, span=3):
    p = Part(ref, "diode", side, value, value)
    dx, dy = (span, 0) if horiz else (0, span)
    p.pin("K", x, y, cathode_net)
    p.pin("A", x + dx, y + dy, anode_net)
    r = dia / P / 2
    half = length / P / 2
    cx, cy = x + dx / 2, y + dy / 2
    if horiz:
        p.body(cx - half, y - r, cx + half, y + r, 0, dia, shape="cylx", color="#c0392b" if "4148" in value else "#202020",
               label=value)
    else:
        p.body(x - r, cy - half, x + r, cy + half, 0, dia, shape="cyly", color="#c0392b" if "4148" in value else "#202020",
               label=value)
    return p


def to92(ref, side, x, y, horiz, nets):
    """2N3904, TO-92: E B C in a row (flat face towards +y / +x), body 4.6 x 3.7 x 4.6 mm."""
    p = Part(ref, "to92", side, "2N3904", "2N3904")
    dx, dy = (1, 0) if horiz else (0, 1)
    for i, n in enumerate("EBC"):
        p.pin(n, x + dx * i, y + dy * i, nets[n])
    cx, cy = x + dx, y + dy
    a, b = 4.6 / P / 2, 3.7 / P / 2
    if horiz:
        p.body(cx - a, cy - b, cx + a, cy + b, 2.0, 6.6, shape="to92", color="#111", label="2N3904")
    else:
        p.body(cx - b, cy - a, cx + b, cy + a, 2.0, 6.6, shape="to92", color="#111", label="2N3904")
    return p


def to220(ref, side, x, y, horiz, nets):
    """IRLZ44N, TO-220 standing: G D S in a row, body 10.4 x 4.5 mm, 9 mm + 6.5 mm tab, ~3 mm up."""
    p = Part(ref, "to220", side, "IRLZ44N", "IRLZ44N")
    dx, dy = (1, 0) if horiz else (0, 1)
    for i, n in enumerate("GDS"):
        p.pin(n, x + dx * i, y + dy * i, nets[n])
    cx, cy = x + dx, y + dy
    a, b = 10.4 / P / 2, 4.5 / P / 2
    if horiz:
        p.body(cx - a, cy - b, cx + a, cy + b, 3.0, 18.5, shape="to220", color="#151515", label="IRLZ44N")
    else:
        p.body(cx - b, cy - a, cx + b, cy + a, 3.0, 18.5, shape="to220", color="#151515", label="IRLZ44N")
    return p


def to220_flat(ref, side, x, y, o, nets):
    """IRLZ44N bent over: G D S in a row, legs bent 90 deg ~3 mm from the board, the body
    (10.4 x 4.5 mm, 15.9 mm long with the tab) lies flat over the low parts next to it.
    o: 0 row along x, body towards +y; 1 along x, towards -y; 2 along y, towards +x; 3 towards -x"""
    p = Part(ref, "to220", side, "IRLZ44N", "IRLZ44N")
    o = int(o) % 4
    along_x = o < 2
    dx, dy = (1, 0) if along_x else (0, 1)
    for i, n in enumerate("GDS"):
        p.pin(n, x + dx * i, y + dy * i, nets[n])
    cx, cy = x + dx, y + dy
    a = 10.4 / P / 2
    start, length = 1.2, 15.9 / P
    sgn = 1 if o in (0, 2) else -1
    if along_x:
        y0 = cy + sgn * start
        p.body(cx - a, y0, cx + a, y0 + sgn * length, 4.6, 9.1, shape="to220f", color="#151515", label="IRLZ44N")
    else:
        x0 = cx + sgn * start
        p.body(x0, cy - a, x0 + sgn * length, cy + a, 4.6, 9.1, shape="to220f", color="#151515", label="IRLZ44N")
    p.bodies[-1]["dir"] = o
    return p


def cap(ref, side, x, y, horiz):
    """470 uF electrolytic, assumed 10 x 13 mm (16 V); leads 5 mm (2 holes) apart, + at pin '+'."""
    p = Part(ref, "cap", side, "470uF", "470uF")
    dx, dy = (2, 0) if horiz else (0, 2)
    p.pin("+", x, y, V5)
    p.pin("-", x + dx, y + dy, GND)
    cx, cy = x + dx / 2, y + dy / 2
    r = 10.0 / P / 2
    p.body(cx - r, cy - r, cx + r, cy + r, 0.3, 13.3, shape="cylz", color="#1b4f9c", label="470uF")
    return p


def cap_disc(ref, side, x, y, horiz, value="10nF"):
    """Small ceramic capacitor (a "103" disc, ~5 x 2.5 mm, ~6 mm tall), leads 5 mm (2 holes) apart.
    No polarity. Update 43: right by the ESP's 5V pin, against the boost's fast ripple."""
    p = Part(ref, "capd", side, value, value)
    dx, dy = (2, 0) if horiz else (0, 2)
    p.pin("1", x, y, V5)
    p.pin("2", x + dx, y + dy, GND)
    cx, cy = x + dx / 2, y + dy / 2
    a, b = 5.0 / P / 2, 2.6 / P / 2
    if horiz:
        p.body(cx - a, cy - b, cx + a, cy + b, 0.5, 6.0, shape="box", color="#d98c2b", label=value)
    else:
        p.body(cx - b, cy - a, cx + b, cy + a, 0.5, 6.0, shape="box", color="#d98c2b", label=value)
    return p


def tact(ref, side, x, y, horiz, net_a, net_b, label):
    """6x6x6 tactile button. Legs 6.5 mm apart (joined inside) and 4.5 mm apart (switched):
    on the 2.54 grid that is 3 x 2 holes — the legs bend a little to fit."""
    p = Part(ref, "tact", side, label, label)
    if horiz:  # joined legs along x
        pts = [("1", x, y, net_a), ("2", x + 3, y, net_a), ("3", x, y + 2, net_b), ("4", x + 3, y + 2, net_b)]
        cx, cy = x + 1.5, y + 1
    else:
        pts = [("1", x, y, net_a), ("2", x, y + 3, net_a), ("3", x + 2, y, net_b), ("4", x + 2, y + 3, net_b)]
        cx, cy = x + 1, y + 1.5
    for n, px, py, net in pts:
        p.pin(n, px, py, net)
    p.groups += [["1", "2"], ["3", "4"]]
    h = 6.0 / P / 2
    p.body(cx - h, cy - h, cx + h, cy + h, 0, 3.5, color="#2a2a2a", label=label)
    p.body(cx - 0.6, cy - 0.6, cx + 0.6, cy + 0.6, 3.5, 6.0, shape="cylz", color="#d24", label="")
    return p


def ldr(ref, side, x, y, horiz):
    """5 mm LDR, head ~5 mm above the board (bend it out through the case later)."""
    p = Part(ref, "ldr", side, "LDR", "LDR")
    dx, dy = (1, 0) if horiz else (0, 1)
    p.pin("1", x, y, V33)
    p.pin("2", x + dx, y + dy, "LDR")
    r = 5.1 / P / 2
    cx, cy = x + dx / 2, y + dy / 2
    p.body(cx - r, cy - r, cx + r, cy + r, 4.0, 6.2, shape="cylz", color="#c9772e", label="LDR")
    return p


def pad(ref, x, y, net, label, group):
    """A hole for a wire that goes off the board."""
    p = Part(ref, "pad", "A", label)
    p.pin("W", x, y, net)
    p.note = group
    return p


# -------------------------------------------------------- the off-board wires
PAD_GROUPS = [
    ("POWER", [("BAT+", "B+"), ("SW-a", "B+"), ("SW-b", "VBAT"), ("BOOST IN+", "VBAT"), ("BOOST OUT+", V5),
               ("GND", GND), ("GND", GND)]),
    ("SPEAKER", [("SPK+", V5), ("SPK-", "SPK_N")]),
    ("MOTOR", [("M+", V33), ("M-", "MOT_N")]),
    ("PROG", [("TX", "ESP_TX"), ("RX", "ESP_RX"), ("GND", GND)]),
    ("OLED", [("GND", GND), ("VCC", V33), ("SCL", "I2C_SCL"), ("SDA", "I2C_SDA")]),
    ("DS3231", [("GND", GND), ("VCC", V33), ("SDA", "I2C_SDA"), ("SCL", "I2C_SCL")]),
    ("MIC", [("GND", GND), ("VDD", V33), ("SD", "I2S_DIN"), ("SCK", "I2S_BCLK"), ("WS", "I2S_WS")]),
    ("TOUCH HEAD", [("GND", GND), ("VCC", V33), ("OUT", "TOUCH_HEAD")]),
    ("TOUCH BACK", [("GND", GND), ("VCC", V33), ("OUT", "TOUCH_BACK")]),
]


# ------------------------------------------------------------ the board ------
class Board:
    def __init__(self, W, H):
        self.W, self.H = W, H
        self.parts = []

    def add(self, p):
        self.parts.append(p)
        return p

    def inside(self, x, y):
        return 0 <= x < self.W and 0 <= y < self.H

    # ---------------------------------------------------- geometry checks --
    def holes(self):
        out = {}
        for p in self.parts:
            for pn in p.pins:
                k = (pn["x"], pn["y"])
                out.setdefault(k, []).append((p, pn))
        return out

    def sky(self, side):
        """holes with any body right above them on this side"""
        out = set()
        for p in self.parts:
            if p.side != side:
                continue
            for b in p.bodies:
                for x in range(math.floor(b["x0"]), math.ceil(b["x1"]) + 1):
                    for y in range(math.floor(b["y0"]), math.ceil(b["y1"]) + 1):
                        if b["x0"] - 0.3 < x < b["x1"] + 0.3 and b["y0"] - 0.3 < y < b["y1"] + 0.3:
                            out.add((x, y))
        return out

    @staticmethod
    def low(b):
        """a body that sits on the board: no hole or solder trail under it. Boards raised on a
        header (2.5 mm and more) let trimmed leads and solder trails pass underneath."""
        return b["z0"] < 1.0

    def covered(self, side):
        """hole -> ref of a body lying (almost) on the board on this side over it."""
        cov = {}
        for p in self.parts:
            if p.side != side:
                continue
            own = {(pn["x"], pn["y"]) for pn in p.pins}
            for b in p.bodies:
                if not self.low(b):
                    continue
                for x in range(math.floor(b["x0"] - 0.3), math.ceil(b["x1"] + 0.3) + 1):
                    for y in range(math.floor(b["y0"] - 0.3), math.ceil(b["y1"] + 0.3) + 1):
                        # a hole's solder blob is ~0.35 holes around it
                        if x + 0.35 > b["x0"] and x - 0.35 < b["x1"] and y + 0.35 > b["y0"] and y - 0.35 < b["y1"]:
                            if (x, y) not in own:
                                cov[(x, y)] = p.ref
        return cov

    def problems(self, strict_outline=True):
        errs = []
        hs = self.holes()
        for k, lst in hs.items():
            if len(lst) > 1:
                errs.append("hole %s used by %s" % (k, ", ".join("%s.%s" % (p.ref, pn["name"]) for p, pn in lst)))
            if not self.inside(*k):
                errs.append("hole %s of %s is off the board" % (k, lst[0][0].ref))
        for side in "AB":
            cov = self.covered(side)
            for k, lst in hs.items():
                if k in cov:
                    errs.append("side %s: %s.%s sits under %s" % (side, lst[0][0].ref, lst[0][1]["name"], cov[k]))
            bodies = [(p, b) for p in self.parts if p.side == side for b in p.bodies]
            for i in range(len(bodies)):
                for j in range(i + 1, len(bodies)):
                    (pa, a), (pb, b) = bodies[i], bodies[j]
                    if pa is pb:
                        continue
                    if overlap(a, b):
                        errs.append("side %s: %s (%s) hits %s (%s)" % (side, pa.ref, a["label"], pb.ref, b["label"]))
        # parts that must stay reachable / on the board
        for p in self.parts:
            if p.kind in ("tact", "to220", "cap", "capd", "diode", "res", "to92", "ldr", "ads", "bmi"):
                for b in p.bodies:
                    if b["x0"] < -0.6 or b["x1"] > self.W - 0.4 or b["y0"] < -0.6 or b["y1"] > self.H - 0.4:
                        if strict_outline:
                            errs.append("%s sticks out of the board" % p.ref)
                        break
        # buttons and the LDR need nothing above them (press it / see light)
        for p in self.parts:
            if p.kind not in ("tact", "ldr"):
                continue
            for q in self.parts:
                if q is p or q.side != p.side:
                    continue
                for a in p.bodies:
                    for b in q.bodies:
                        if b["z1"] > a["z0"] and a["x0"] < b["x1"] and b["x0"] < a["x1"] and a["y0"] < b["y1"] and \
                                b["y0"] < a["y1"]:
                            errs.append("%s is covered by %s" % (p.ref, q.ref))
        return errs

    # ------------------------------------------------------------ routing --
    def route(self, order=None, rng=None):
        """Routes every net with solder trails / wires along the holes, on either side.
        A hole belongs to at most one net (both sides are plated: a hole joins its two faces)."""
        owner = {}
        for p in self.parts:
            for pn in p.pins:
                owner[(pn["x"], pn["y"])] = pn["net"] or ("NC:" + p.ref + "." + pn["name"])
        cov = {s: self.covered(s) for s in "AB"}
        # segments can't run under a body that lies on the board
        blocked_seg = {"A": set(), "B": set()}
        for s in "AB":
            for p in self.parts:
                if p.side != s:
                    continue
                for b in p.bodies:
                    if not self.low(b):
                        continue
                    for x in range(-1, self.W + 1):
                        for y in range(-1, self.H + 1):
                            for dx, dy in ((1, 0), (0, 1)):
                                mx, my = x + dx / 2, y + dy / 2
                                if b["x0"] - 0.25 < mx < b["x1"] + 0.25 and b["y0"] - 0.25 < my < b["y1"] + 0.25:
                                    blocked_seg[s].add((x, y, x + dx, y + dy))
        # terminals and the groups joined inside parts
        terms = {}
        for p in self.parts:
            names = {pn["name"]: pn for pn in p.pins}
            grouped = set()
            for g in p.groups:
                net = names[g[0]]["net"]
                if net:
                    terms.setdefault(net, []).append([(names[n]["x"], names[n]["y"]) for n in g])
                    grouped |= set(g)
            for pn in p.pins:
                if pn["net"] and pn["name"] not in grouped:
                    terms.setdefault(pn["net"], []).append([(pn["x"], pn["y"])])
        nets = list(terms)
        if order is None:
            nets.sort(key=lambda n: -sum(len(g) for g in terms[n]))
        else:
            nets = order
        segs = []   # (net, side, (x0,y0), (x1,y1))
        failed = []
        for net in nets:
            groups = terms[net]
            if len(groups) < 2:
                continue
            tree = set(groups[0])
            left = [set(g) for g in groups[1:]]
            while left:
                target_of = {}
                for i, g in enumerate(left):
                    for h in g:
                        target_of[h] = i
                path = self._dijkstra(tree, target_of, net, owner, cov, blocked_seg, segs)
                if path is None:
                    failed.append(net)
                    break
                (end, steps) = path
                gi = target_of[end]
                for (a, b, side) in steps:
                    segs.append((net, side, a, b))
                    for h in (a, b):
                        if owner.get(h) is None:
                            owner[h] = net
                        tree.add(h)
                tree |= left[gi]
                left.pop(gi)
        return segs, failed, owner

    def _dijkstra(self, sources, target_of, net, owner, cov, blocked, segs):
        used = {(s, a, b) for (_n, s, a, b) in segs} | {(s, b, a) for (_n, s, a, b) in segs}
        pq = []
        best = {}
        for h in sources:
            for side in "AB":
                st = (h, side, None)
                best[st] = 0.0
                heapq.heappush(pq, (0.0, h, side, None, None))
        prev = {}
        while pq:
            c, h, side, d, _ = heapq.heappop(pq)
            if best.get((h, side, d), 1e9) < c:
                continue
            if h in target_of and h not in sources:
                steps = []
                st = (h, side, d)
                while st in prev:
                    pst, seg = prev[st]
                    if seg:
                        steps.append(seg)
                    st = pst
                return h, steps[::-1]
            # change side at this hole
            os_ = "B" if side == "A" else "A"
            nst = (h, os_, d)
            nc = c + 0.4
            if nc < best.get(nst, 1e9):
                best[nst] = nc
                prev[nst] = ((h, side, d), None)
                heapq.heappush(pq, (nc, h, os_, d, None))
            x, y = h
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if not self.inside(nx, ny):
                    continue
                nh = (nx, ny)
                o = owner.get(nh)
                if o is not None and o != net:
                    continue
                if nh in cov[side] and o is None:
                    continue
                key = (min(x, nx), min(y, ny), max(x, nx), max(y, ny))
                if key in blocked[side]:
                    continue
                if (side, h, nh) in used:
                    continue
                turn = 0.0 if d is None or d == (dx, dy) else 0.35
                nc = c + 1.0 + turn
                nst = (nh, side, (dx, dy))
                if nc < best.get(nst, 1e9):
                    best[nst] = nc
                    prev[nst] = ((h, side, d), (h, nh, side))
                    heapq.heappush(pq, (nc, nh, side, (dx, dy), None))
        return None


# ------------------------------------------------------------ placement ------
MOVABLE = {  # ref: (sides it may go on)
    "R1": "AB", "R2": "AB", "R3": "AB", "R4": "AB", "R5": "AB", "R6": "AB",
    "D1": "B", "D2": "AB", "Q1": "AB", "Q2": "B", "C1": "B", "SW1": "B", "SW2": "B", "LDR1": "B",
    "R7": "AB", "C2": "B",  # update 43: RX pull-up, 10 nF on 5V
    "M2": "B",
}


def make(ref, side, x, y, h):
    if ref == "R1": return res_flat("R1", side, x, y, h, ("SPK_PWM", "GATE"), "100R")
    if ref == "R2": return res_flat("R2", side, x, y, h, ("GATE", GND), "10k")
    if ref == "R3": return res_flat("R3", side, x, y, h, ("MOT_PWM", "BASE"), "1k")
    if ref == "R4": return res_flat("R4", side, x, y, h, ("LDR", GND), "10k")
    if ref == "R5": return res_flat("R5", side, x, y, h, ("VBAT", "VBAT_SENSE"), "100k")
    if ref == "R6": return res_flat("R6", side, x, y, h, ("VBAT_SENSE", GND), "100k")
    if ref == "D1": return diode_flat("D1", side, x, y, h, "SPK_N", V5, "1N5819", 2.7, 5.2, span=4)
    if ref == "D2": return diode_flat("D2", side, x, y, h, "MOT_N", V33, "1N4148", 1.9, 4.0, span=3)
    if ref == "Q1": return to92("Q1", side, x, y, h, {"E": GND, "B": "BASE", "C": "MOT_N"})
    if ref == "Q2": return to220_flat("Q2", side, x, y, h, {"G": "GATE", "D": "SPK_N", "S": GND})
    if ref == "C1": return cap("C1", side, x, y, h)
    if ref == "C2": return cap_disc("C2", side, x, y, h)
    if ref == "R7": return res_flat("R7", side, x, y, h, ("ESP_RX", V33), "10k")
    if ref == "SW1": return tact("SW1", side, x, y, h, "ESP_IO0", GND, "BOOT")
    if ref == "SW2": return tact("SW2", side, x, y, h, "ESP_RST", GND, "RESET")
    if ref == "LDR1": return ldr("LDR1", side, x, y, h)
    if ref == "M2": return bmi(x, y, side, -1 if h else 1)
    raise KeyError(ref)


def perimeter(W, H):
    return [(x, 0) for x in range(W)] + [(W - 1, y) for y in range(1, H)] + \
           [(x, H - 1) for x in range(W - 2, -1, -1)] + [(0, y) for y in range(H - 2, 0, -1)]


ALL_PADS = [(g, label, net) for g, pins in PAD_GROUPS for (label, net) in pins]


def fixed_pads(W, H):
    """pads put right next to the ESP pin they belong to (index in ALL_PADS -> hole)"""
    want = {("PROG", "TX"): (0, H - 8), ("PROG", "RX"): (0, H - 7), ("MIC", "WS"): (0, H - 6),
            ("MIC", "SD"): (0, H - 5), ("TOUCH HEAD", "OUT"): (W - 1, H - 7), ("MIC", "SCK"): (W - 1, H - 4)}
    out = {}
    for i, (g, label, net) in enumerate(ALL_PADS):
        if (g, label) in want:
            out[i] = want[(g, label)]
    return out


def base(W, H):
    b = Board(W, H)
    b.add(esp(0, H - 9))
    b.add(ads(2, H - 11, flip=True, side="A", dirx=1, standoff=2.5))
    return b


def build(W, H, c):
    b = base(W, H)
    for ref in MOVABLE:
        if ref in c:
            b.add(make(ref, *c[ref]))
    if "pads" in c:
        for i, (g, label, net) in enumerate(ALL_PADS):
            x, y = c["pads"][i]
            b.add(pad("J%d" % (i + 1), x, y, net, "%s %s" % (g, label), g))
    return b


def pad_ok(b):
    """holes a wire can go into: free, and open on at least one side"""
    taken = set(b.holes()) | set(b.covered("A")) | set(b.covered("B"))
    sky = {s: b.sky(s) for s in "AB"}
    return [h for h in perimeter(b.W, b.H) if h not in taken and not (h in sky["A"] and h in sky["B"])]


def place_pads(W, H, c, rng):
    b = build(W, H, {k: v for k, v in c.items() if k != "pads"})
    fx = fixed_pads(W, H)
    free = [h for h in pad_ok(b) if h not in fx.values()]
    need = len(ALL_PADS) - len(fx)
    if len(free) < need:
        return None
    # keep groups together: walk the ring from a random start
    k = rng.randrange(len(free))
    pads = {}
    for i in range(len(ALL_PADS)):
        if i in fx:
            pads[i] = fx[i]
        else:
            pads[i] = free[k % len(free)]
            k += 1
    return [pads[i] for i in range(len(ALL_PADS))]


def part_cov(b, p):
    """holes covered by the low bodies of part p (its own pins excluded)"""
    own = {(pn["x"], pn["y"]) for pn in p.pins}
    cov = set()
    for bd in p.bodies:
        if not b.low(bd):
            continue
        for x in range(math.floor(bd["x0"] - 0.3), math.ceil(bd["x1"] + 0.3) + 1):
            for y in range(math.floor(bd["y0"] - 0.3), math.ceil(bd["y1"] + 0.3) + 1):
                if x + 0.35 > bd["x0"] and x - 0.35 < bd["x1"] and y + 0.35 > bd["y0"] and y - 0.35 < bd["y1"]:
                    if (x, y) not in own:
                        cov.add((x, y))
    return cov


def overlap(a, b, za=True):
    return a["x0"] < b["x1"] - 0.02 and b["x0"] < a["x1"] - 0.02 and a["y0"] < b["y1"] - 0.02 and \
        b["y0"] < a["y1"] - 0.02 and (not za or (a["z0"] < b["z1"] + 0.15 and b["z0"] < a["z1"] + 0.15))


def fits(b, p, extra_holes=()):
    """quick check of one new part against a board that is already fine"""
    mine = {(pn["x"], pn["y"]) for pn in p.pins}
    if any(not b.inside(*h) for h in mine):
        return False
    holes = set(b.holes()) | set(extra_holes)
    if mine & holes:
        return False
    for bd in p.bodies:
        if bd["x0"] < -0.6 or bd["x1"] > b.W - 0.4 or bd["y0"] < -0.6 or bd["y1"] > b.H - 0.4:
            return False
    if part_cov(b, p) & holes:
        return False
    for q in b.parts:
        if mine & part_cov(b, q):
            return False
        if q.side != p.side:
            continue
        for x in p.bodies:
            for y in q.bodies:
                if overlap(x, y):
                    return False
                if p.kind in ("tact", "ldr") and y["z1"] > x["z0"] and overlap(x, y, False):
                    return False
                if q.kind in ("tact", "ldr") and x["z1"] > y["z0"] and overlap(x, y, False):
                    return False
    return True


def random_state(W, H, rng):
    c = {}
    order = ["M2", "C1", "Q2", "SW1", "SW2", "LDR1", "D1", "Q1", "D2", "C2", "R1", "R2", "R3", "R4", "R5", "R6", "R7"]
    fx = set(fixed_pads(W, H).values())
    b = base(W, H)
    for ref in order:
        hs = (0, 1, 2, 3) if ref == "Q2" else (True, False)
        opts = [(s, x, y, h) for s in MOVABLE[ref] for x in range(W) for y in range(H) for h in hs]
        rng.shuffle(opts)
        for o in opts:
            p = make(ref, *o)
            if fits(b, p, fx):
                c[ref] = o
                b.add(p)
                break
        else:
            return None
    if b.problems():
        return None
    c["pads"] = place_pads(W, H, c, rng)
    if c["pads"] is None:
        return None
    return c


def group_cost(c):
    cost = 0.0
    for i in range(1, len(ALL_PADS)):
        if ALL_PADS[i][0] == ALL_PADS[i - 1][0]:
            (x0, y0), (x1, y1) = c["pads"][i - 1], c["pads"][i]
            cost += abs(x0 - x1) + abs(y0 - y1) - 1
    return cost


def mutate(c, W, H, rng):
    n = dict(c)
    r = rng.random()
    fx = fixed_pads(W, H)
    if r < 0.25:
        pads = list(n["pads"])
        movable = [i for i in range(len(pads)) if i not in fx]
        i = rng.choice(movable)
        if rng.random() < 0.5:
            j = rng.choice(movable)
            pads[i], pads[j] = pads[j], pads[i]
        else:
            b = build(W, H, {k: v for k, v in n.items() if k != "pads"})
            free = [h for h in pad_ok(b) if h not in pads]
            if not free:
                return None
            pads[i] = rng.choice(free)
        n["pads"] = pads
    elif r < 0.33:
        rs = ["R1", "R2", "R3", "R4", "R5", "R6"]
        i, j = rng.sample(rs, 2)
        n[i], n[j] = n[j], n[i]
    else:
        ref = rng.choice(list(MOVABLE))
        side, x, y, h = n[ref]
        q = rng.random()
        if q < 0.12:
            side = rng.choice(MOVABLE[ref])
        elif q < 0.25:
            h = rng.randrange(4) if ref == "Q2" else (not h)
        elif q < 0.35:
            x, y = rng.randrange(0, W), rng.randrange(0, H)
        else:
            x += rng.randint(-2, 2)
            y += rng.randint(-2, 2)
        n[ref] = (side, x, y, h)
    return n


def evaluate(W, H, c, iters=25):
    if c is None:
        return None
    b = build(W, H, c)
    if b.problems():
        return None
    conns, cost = route_mix(b)
    failed = [x["net"] for x in conns if x["kind"] == "fail"]
    return cost + 3.0 * group_cost(c), conns, failed


def count_vias(segs):
    sides = {}
    for (n, s, a, bb) in segs:
        for h in (a, bb):
            sides.setdefault((n, h), set()).add(s)
    return sum(1 for v in sides.values() if len(v) > 1)


def anneal(W, H, iters, seed=1, verbose=True, start=None, T0=15.0, save=None, tlimit=None):
    import time as _t
    t_start = _t.time()
    rng = random.Random(seed)
    cur = None
    if start is not None:
        ev = evaluate(W, H, start)
        if ev:
            cur = (ev[0], start, ev[1], ev[2])
    tries = 0
    while cur is None:
        c = random_state(W, H, rng)
        tries += 1
        ev = evaluate(W, H, c)
        if ev:
            cur = (ev[0], c, ev[1], ev[2])
        if tries > 200:
            return None
    if verbose:
        print("start after %d tries: %.1f %s" % (tries, cur[0], cur[3]), file=sys.stderr)
    best = cur
    for t in range(iters):
        T = T0 * (1 - t / iters) ** 2 + 0.2
        n = mutate(cur[1], W, H, rng)
        ev = evaluate(W, H, n)
        if not ev:
            continue
        d = ev[0] - cur[0]
        if d <= 0 or rng.random() < math.exp(-d / T):
            cur = (ev[0], n, ev[1], ev[2])
            if cur[0] < best[0]:
                best = cur
                if verbose:
                    print("  %d: %.1f unrouted=%s" % (t, best[0], best[3]), file=sys.stderr)
                if save:
                    json.dump(best[1], open(save, "w"))
        if tlimit and _t.time() - t_start > tlimit:
            break
    return best


def export(b, segs, path):
    parts = []
    for p in b.parts:
        parts.append(dict(ref=p.ref, kind=p.kind, side=p.side, title=p.title, value=p.value, note=p.note,
                          pins=p.pins, bodies=p.bodies))
    out = dict(W=b.W, H=b.H, pitch=P, parts=parts,
               segs=[dict(net=n, side=s, a=list(a), b=list(bb)) for (n, s, a, bb) in segs],
               colors=NET_COLOR)
    with open(path, "w") as f:
        json.dump(out, f, indent=1)


SIZES = {
    "ESP32-S3-CAM (HW-679)": "27 x 40.5 mm, 2 x 8 pins, rows 22.86 mm (0.9\") apart — same form factor as the ESP32-CAM",
    "ADS1115 module": "28.3 x 18 mm, 10 pins (VDD GND SCL SDA ADDR ALRT A0 A1 A2 A3) along the long edge",
    "GY-BMI160": "13 x 18 mm, 2.54 mm pitch (pins: VIN 3V3 GND SCL SDA CS SAO)",
    "IRLZ44N (TO-220)": "10.4 x 4.5 mm, 9 mm body + tab, leads 2.54 mm",
    "2N3904 (TO-92)": "4.6 x 3.7 x 4.6 mm, leads 2.54 mm",
    "470 uF": "assumed 10 x 13 mm, leads 5 mm",
    "6x6x6 button": "6 x 6 x 6 mm, legs 6.5 x 4.5 mm",
}

# ------------------------------------------------- negotiated-congestion router
def route_pf(b, iters=60, verbose=False):
    """PathFinder: route every net, let nets share holes at a price, raise the price where they
    clash, repeat until no hole is shared. Returns (segs, failed_nets)."""
    W, H = b.W, b.H
    pin_owner = {}
    for p in b.parts:
        for pn in p.pins:
            pin_owner[(pn["x"], pn["y"])] = pn["net"] or ("NC:" + p.ref + "." + pn["name"])
    cov = {s: b.covered(s) for s in "AB"}
    blocked = {"A": set(), "B": set()}
    for s in "AB":
        for p in b.parts:
            if p.side != s:
                continue
            for bd in p.bodies:
                if not b.low(bd):
                    continue
                for x in range(math.floor(bd["x0"]) - 1, math.ceil(bd["x1"]) + 1):
                    for y in range(math.floor(bd["y0"]) - 1, math.ceil(bd["y1"]) + 1):
                        for dx, dy in ((1, 0), (0, 1)):
                            mx, my = x + dx / 2, y + dy / 2
                            if bd["x0"] - 0.25 < mx < bd["x1"] + 0.25 and bd["y0"] - 0.25 < my < bd["y1"] + 0.25:
                                blocked[s].add(((x, y), (x + dx, y + dy)))
                                blocked[s].add(((x + dx, y + dy), (x, y)))
    nbr = {}
    for x in range(W):
        for y in range(H):
            for s in "AB":
                lst = []
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if not (0 <= nx < W and 0 <= ny < H):
                        continue
                    if ((x, y), (nx, ny)) in blocked[s]:
                        continue
                    if (nx, ny) in cov[s] and (nx, ny) not in pin_owner:
                        continue
                    lst.append((nx, ny))
                nbr[((x, y), s)] = lst
    terms = {}
    for p in b.parts:
        names = {pn["name"]: pn for pn in p.pins}
        grouped = set()
        for g in p.groups:
            net = names[g[0]]["net"]
            if net:
                terms.setdefault(net, []).append([(names[n]["x"], names[n]["y"]) for n in g])
                grouped |= set(g)
        for pn in p.pins:
            if pn["net"] and pn["name"] not in grouped:
                terms.setdefault(pn["net"], []).append([(pn["x"], pn["y"])])
    nets = [n for n in terms if len(terms[n]) > 1]
    nets.sort(key=lambda n: -len(terms[n]))
    hist = {}
    pres = 0.6
    use = {}        # hole -> set of nets
    routes = {}     # net -> (holes set, segs list)
    VIA = 0.6

    def search(net, tree, targets):
        dist = {}
        pq = []
        for h in tree:
            for s in "AB":
                dist[(h, s)] = 0.0
                pq.append((0.0, h, s))
        heapq.heapify(pq)
        prev = {}
        while pq:
            c, h, s = heapq.heappop(pq)
            if c > dist.get((h, s), 1e18):
                continue
            if h in targets:
                path = []
                st = (h, s)
                while st in prev:
                    pst = prev[st]
                    if pst[0] != st[0]:
                        path.append((pst[0], st[0], st[1]))
                    st = pst
                return h, path
            o = (h, "B" if s == "A" else "A")
            nc = c + VIA
            if nc < dist.get(o, 1e18):
                dist[o] = nc
                prev[o] = (h, s)
                heapq.heappush(pq, (nc, o[0], o[1]))
            for nh in nbr[(h, s)]:
                po = pin_owner.get(nh)
                if po is not None and po != net:
                    continue
                others = len(use.get(nh, ())) - (1 if net in use.get(nh, ()) else 0)
                cost = (1.0 + hist.get(nh, 0.0)) * (1.0 + pres * others)
                nc = c + cost
                if nc < dist.get((nh, s), 1e18):
                    dist[(nh, s)] = nc
                    prev[(nh, s)] = (h, s)
                    heapq.heappush(pq, (nc, nh, s))
        return None

    failed = []
    for it in range(iters):
        failed = []
        for net in nets:
            if net in routes:
                for h in routes[net][0]:
                    use[h].discard(net)
            groups = terms[net]
            tree = set(groups[0])
            holes = set(tree)
            segs = []
            left = [set(g) for g in groups[1:]]
            ok = True
            while left:
                tg = {}
                for i, g in enumerate(left):
                    for h in g:
                        tg[h] = i
                r = search(net, tree, tg)
                if r is None:
                    ok = False
                    break
                end, path = r
                for (a, bb, s) in path:
                    segs.append((net, s, a, bb))
                    tree.add(a)
                    tree.add(bb)
                    holes.add(a)
                    holes.add(bb)
                gi = tg[end]
                tree |= left[gi]
                holes |= left[gi]
                left.pop(gi)
            if not ok:
                failed.append(net)
            routes[net] = (holes, segs)
            for h in holes:
                use.setdefault(h, set()).add(net)
        shared = [h for h, s in use.items() if len(s) > 1]
        if verbose:
            print("iter %d shared %d failed %s" % (it, len(shared), failed), file=sys.stderr)
        if not shared and not failed:
            break
        for h in shared:
            hist[h] = hist.get(h, 0.0) + 0.5 * (len(use[h]) - 1)
        pres *= 1.6
    shared = [h for h, s in use.items() if len(s) > 1]
    segs = [sg for n in nets for sg in routes[n][1]]
    # dedupe (a segment can be found twice when a tree reuses itself)
    seen = set()
    out = []
    for sg in segs:
        k = (sg[0], sg[1], min(sg[2], sg[3]), max(sg[2], sg[3]))
        if k not in seen:
            seen.add(k)
            out.append(sg)
    bad = sorted({n for h in shared for n in use[h]})
    return out, failed + bad


# ---------------------------------------------- solder trails + insulated wires
def attach_sides(b):
    """hole -> sides where a wire / trail can be soldered to it (pins only)"""
    out = {}
    cov = {s: b.covered(s) for s in "AB"}
    for p in b.parts:
        for pn in p.pins:
            h = (pn["x"], pn["y"])
            ok = []
            for s in "AB":
                if h in cov[s]:
                    continue
                if p.side == s and p.kind in ("esp", "ads", "bmi", "link", "linkm"):
                    continue  # socket / header plastic sits on that side
                ok.append(s)
            out[h] = ok
    return out


def route_mix(b, wire_cost=4.0, max_trail=12, slack=4):
    """Every net becomes a tree. Neighbouring holes are joined by a solder bridge, short runs by a
    solder trail over free holes, everything else by a thin insulated wire."""
    W, H = b.W, b.H
    owner = {}
    for p in b.parts:
        for pn in p.pins:
            owner[(pn["x"], pn["y"])] = pn["net"] or ("NC:" + p.ref + "." + pn["name"])
    cov = {s: b.covered(s) for s in "AB"}
    att = attach_sides(b)
    blocked = {"A": set(), "B": set()}
    for s in "AB":
        for p in b.parts:
            if p.side != s:
                continue
            for bd in p.bodies:
                if not b.low(bd):
                    continue
                for x in range(math.floor(bd["x0"]) - 1, math.ceil(bd["x1"]) + 1):
                    for y in range(math.floor(bd["y0"]) - 1, math.ceil(bd["y1"]) + 1):
                        for dx, dy in ((1, 0), (0, 1)):
                            mx, my = x + dx / 2, y + dy / 2
                            if bd["x0"] - 0.25 < mx < bd["x1"] + 0.25 and bd["y0"] - 0.25 < my < bd["y1"] + 0.25:
                                blocked[s].add(((x, y), (x + dx, y + dy)))
                                blocked[s].add(((x + dx, y + dy), (x, y)))
    terms = {}
    for p in b.parts:
        names = {pn["name"]: pn for pn in p.pins}
        grouped = set()
        for g in p.groups:
            net = names[g[0]]["net"]
            if net:
                terms.setdefault(net, []).append([(names[n]["x"], names[n]["y"]) for n in g])
                grouped |= set(g)
        for pn in p.pins:
            if pn["net"] and pn["name"] not in grouped:
                terms.setdefault(pn["net"], []).append([(pn["x"], pn["y"])])
    hole_side = {}  # (net, hole) -> sides it is reachable on (pins: att; trail holes: both)
    for h, s in att.items():
        hole_side[h] = set(s)

    def man(a, c):
        return abs(a[0] - c[0]) + abs(a[1] - c[1])

    # MST per net over the groups (Prim, Manhattan between closest holes)
    edges = []
    for net, groups in terms.items():
        if len(groups) < 2:
            continue
        inn = [0]
        rest = list(range(1, len(groups)))
        while rest:
            best = None
            for i in inn:
                for j in rest:
                    for a in groups[i]:
                        for c in groups[j]:
                            d = man(a, c)
                            common = hole_side.get(a, set()) & hole_side.get(c, set())
                            d2 = d + (0 if common else 0.5)
                            if best is None or d2 < best[0]:
                                best = (d2, i, j, a, c)
            _, i, j, a, c = best
            edges.append((net, a, c))
            inn.append(j)
            rest.remove(j)
    edges.sort(key=lambda e: man(e[1], e[2]))
    conns = []
    cost = 0.0
    pending = []
    # 1) bridges between neighbours
    for (net, a, c) in edges:
        if man(a, c) == 1:
            sides = [s for s in "AB" if s in att[a] and s in att[c] and (a, c) not in blocked[s]]
            if sides:
                s = "B" if "B" in sides else sides[0]
                conns.append(dict(kind="bridge", net=net, side=s, path=[a, c]))
                cost += 1
                continue
        pending.append((net, a, c))

    # components per net (holes joined so far), for Steiner-like joins
    comp = {}

    def find(k):
        while comp.setdefault(k, k) != k:
            comp[k] = comp[comp[k]]
            k = comp[k]
        return k

    def union(k1, k2):
        comp[find(k1)] = find(k2)

    def members(net, h):
        r = find((net, h))
        return [hh for (n, hh) in list(comp) if n == net and find((n, hh)) == r]

    for net, groups in terms.items():
        for g in groups:
            for h in g:
                union((net, g[0]), (net, h))
    for cn in conns:
        union((cn["net"], cn["path"][0]), (cn["net"], cn["path"][-1]))
    extra_side = {}  # trail holes: solderable on both sides

    def sides_of(h):
        return att[h] if h in att else [s for s in "AB" if h not in cov[s]]

    # 2) solder trails over free holes (may change side at a free hole)
    def trail(net, A, C):
        Cset = set(C)
        dmin = min(man(x, y) for x in A for y in C)
        if dmin > max_trail:
            return None
        lim = dmin + slack
        start = [(h, s) for h in A for s in sides_of(h)]
        prev = {st: None for st in start}
        dist = {st: 0 for st in start}
        q = list(start)
        k = 0
        while k < len(q):
            st = q[k]
            k += 1
            h, s = st
            if h in Cset and s in sides_of(h) and dist[st] > 0:
                path = []
                while st is not None:
                    path.append(st)
                    st = prev[st]
                return path[::-1]
            if dist[st] >= lim:
                continue
            nxt = []
            o_side = "B" if s == "A" else "A"
            if h not in owner and h not in cov[o_side]:
                nxt.append((h, o_side))
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nh = (h[0] + dx, h[1] + dy)
                if not b.inside(*nh) or (h, nh) in blocked[s]:
                    continue
                if nh in Cset:
                    if s in sides_of(nh):
                        nxt.append((nh, s))
                    continue
                if nh in owner or nh in cov[s]:
                    continue
                nxt.append((nh, s))
            for n2 in nxt:
                if n2 not in dist:
                    dist[n2] = dist[st] + (1 if n2[0] != h else 0)
                    prev[n2] = st
                    q.append(n2)
        return None

    pending2 = []
    for (net, a0, c0) in pending:
        if find((net, a0)) == find((net, c0)):
            continue
        A, C = members(net, a0), members(net, c0)
        path = trail(net, A, C)
        if path:
            for (h, s) in path:
                if h not in owner:
                    owner[h] = net
                union((net, h), (net, a0))
            run = [path[0]]
            for st in path[1:]:
                if st[0] == run[-1][0]:  # side change
                    if len(run) > 1:
                        conns.append(dict(kind="trail", net=net, side=run[-1][1], path=[h for h, _ in run]))
                    run = [st]
                else:
                    run.append(st)
            if len(run) > 1:
                conns.append(dict(kind="trail", net=net, side=run[-1][1], path=[h for h, _ in run]))
            steps = sum(1 for i in range(1, len(path)) if path[i][0] != path[i - 1][0])
            vias = sum(1 for i in range(1, len(path)) if path[i][0] == path[i - 1][0])
            cost += steps + 0.5 * vias
        else:
            pending2.append((net, a0, c0))
    # 3) insulated wires between the closest holes of the two parts of the net
    for (net, a0, c0) in pending2:
        if find((net, a0)) == find((net, c0)):
            continue
        A, C = members(net, a0), members(net, c0)
        best = None
        for x in A:
            for y in C:
                common = [s for s in "AB" if s in sides_of(x) and s in sides_of(y)]
                if common:
                    d = man(x, y)
                    if best is None or d < best[0]:
                        best = (d, x, y, common)
        if best:
            d, x, y, common = best
            sd = "B" if "B" in common else common[0]
            conns.append(dict(kind="wire", net=net, side=sd, path=[x, y]))
            cost += wire_cost + 1.0 * d
            union((net, x), (net, y))
            continue
        # no common side: go through a free hole
        bestv = None
        for xx in range(W):
            for yy in range(H):
                h = (xx, yy)
                if h in owner or h in cov["A"] or h in cov["B"]:
                    continue
                for x in A:
                    for y in C:
                        d = man(x, h) + man(h, y)
                        if bestv is None or d < bestv[0]:
                            bestv = (d, x, h, y)
        if bestv is None:
            cost += 1000
            conns.append(dict(kind="fail", net=net, side="A", path=[a0, c0]))
            continue
        _, x, h, y = bestv
        owner[h] = net
        for (p0, p1, s) in ((x, h, sides_of(x)[0]), (h, y, sides_of(y)[0])):
            if man(p0, p1) == 1 and (p0, p1) not in blocked[s] and p0 not in cov[s] and p1 not in cov[s]:
                conns.append(dict(kind="bridge", net=net, side=s, path=[p0, p1]))
                cost += 1
            else:
                conns.append(dict(kind="wire", net=net, side=s, path=[p0, p1]))
                cost += wire_cost + 1.0 * man(p0, p1)
        union((net, x), (net, h))
        union((net, h), (net, y))
        cost += 0.5
    # wires: crossing each other or running over a part on their side looks bad and is fiddly
    wires = [x for x in conns if x["kind"] == "wire"]
    rects = {s: [] for s in "AB"}
    for p in b.parts:
        for bd in p.bodies:
            if bd["z0"] < 6.0:
                rects[p.side].append((p, bd))
    for w in wires:
        a, c = w["path"]
        for (p, bd) in rects[w["side"]]:
            if seg_hits_rect(a, c, bd):
                cost += 3.0 if bd["z1"] < 6 else 8.0
    for i in range(len(wires)):
        for j in range(i + 1, len(wires)):
            if wires[i]["side"] == wires[j]["side"] and segs_cross(wires[i]["path"], wires[j]["path"]):
                cost += 3.0
    return conns, cost


def seg_hits_rect(a, c, bd, shrink=0.15):
    x0, y0, x1, y1 = bd["x0"] + shrink, bd["y0"] + shrink, bd["x1"] - shrink, bd["y1"] - shrink
    if x0 >= x1 or y0 >= y1:
        return False
    # Liang-Barsky clip
    t0, t1 = 0.0, 1.0
    dx, dy = c[0] - a[0], c[1] - a[1]
    for p_, q_ in ((-dx, a[0] - x0), (dx, x1 - a[0]), (-dy, a[1] - y0), (dy, y1 - a[1])):
        if p_ == 0:
            if q_ < 0:
                return False
        else:
            t = q_ / p_
            if p_ < 0:
                t0 = max(t0, t)
            else:
                t1 = min(t1, t)
    return t0 < t1 - 1e-9 and (t1 - t0) * math.hypot(dx, dy) > 0.3


def segs_cross(p, q):
    (a, b), (c, d) = p, q
    if len({a, b, c, d}) < 4:
        return False

    def orient(u, v, w):
        return (v[0] - u[0]) * (w[1] - u[1]) - (v[1] - u[1]) * (w[0] - u[0])
    o1, o2, o3, o4 = orient(a, b, c), orient(a, b, d), orient(c, d, a), orient(c, d, b)
    return o1 * o2 < 0 and o3 * o4 < 0
