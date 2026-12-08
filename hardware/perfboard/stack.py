"""Two stacked perfboards for the Desk Robot.

Upper board (U, 10 x 8 holes): the ESP's two 1x8 female sockets on the outer columns and, right
inside them, two 1x8 male headers pushed through long-end-down (plastic on top). On the underside
of U every ESP pin is joined to its male pin by a solder bridge (16 bridges). Nothing else.

Lower board (L): everything else. The male pins of U plug into two 1x8 female sockets on L, so U
sits 8.5 mm above L and the ESP another 10 mm higher. All the parts of L stand on its top face (A)
except the ones that must be reachable or see light from outside (buttons, LDR) and the big
470 uF capacitor, which only fit on the bottom face (B); all solder work of L is on B.

Coordinates: both boards share one grid (U's holes sit right above L's holes). x to the right,
y downwards, seen from above; the ESP's camera end is towards y = 0.
"""
import json
import math
import random
import sys

import perf
from perf import (GND, V33, V5, P, Part, Board, res_flat, diode_flat, to92, cap, cap_disc, tact, ldr, pad,
                  PAD_GROUPS, ALL_PADS, fits, overlap, route_mix, group_cost, perimeter)

UX, UW, UH = 1, 10, 8        # U: left ESP socket column on the shared grid, size in holes
GAP = 8.5                    # L top -> U bottom (height of a 1x8 female socket)
U_Z = GAP + 1.6              # U top face above L's top face
ESP_Z = U_Z + 8.5            # ESP board underside above L's top face

ESP_LEFT = [("RST", "ESP_RST"), ("TX", "ESP_TX"), ("RX", "ESP_RX"), ("IO19", "I2S_WS"), ("IO20", "I2S_DIN"),
            ("IO0", "ESP_IO0"), ("GND", GND), ("3V3", V33)]
ESP_RIGHT = [("IO41", "I2C_SDA"), ("IO40", "I2C_SCL"), ("IO39", "TOUCH_HEAD"), ("IO38", "SPK_PWM"),
             ("IO47", "MOT_PWM"), ("IO14", "I2S_BCLK"), ("GND2", GND), ("VCC", V5)]


def esp_box(yU):
    """ESP outline on the shared grid (x0, y0, x1, y1)"""
    w = 27.0 / P
    cx = UX + 4.5
    yb = yU + 7 + 3.5 / P
    return cx - w / 2, yb - 40.5 / P, cx + w / 2, yb


def link(yU):
    """The two 1x8 female sockets on L that take U's male pins; plus the space U and the ESP take
    above L (only for collision checks, the viewer draws U on its own)."""
    p = Part("X1", "link", "A", "سوکت‌های طبقه‌ی پایین (به نری‌های طبقه‌ی بالا)")
    for i, (n, net) in enumerate(ESP_LEFT):
        p.pin(n, UX + 1, yU + i, net)
    for i, (n, net) in enumerate(ESP_RIGHT):
        p.pin(n, UX + 8, yU + i, net)
    p.groups.append(["GND", "GND2"])  # joined on the ESP board, through U
    for x in (UX + 1, UX + 8):
        p.body(x - 0.5, yU - 0.5, x + 0.5, yU + 7.5, 0, GAP, color="#222", label="socket 1x8")
    # U itself and the solder bridges under it (~1 mm)
    p.body(UX - 0.5, yU - 0.5, UX + UW - 0.5, yU + UH - 0.5, GAP - 1.0, U_Z, color="#2f7d4a", label="(upper board)")
    for x in (UX, UX + 1, UX + 8, UX + 9):  # ESP sockets and male headers on top of U
        p.body(x - 0.5, yU - 0.5, x + 0.5, yU + 7.5, U_Z, ESP_Z, color="#222", label="(upper sockets)")
    x0, y0, x1, y1 = esp_box(yU)
    p.body(x0, y0, x1, y1, ESP_Z - 2.0, ESP_Z + 7.0, color="#1e3a5f", label="(ESP)")
    return p


def upper(yU):
    """U's parts and its 16 bridges (on U's underside)."""
    e = perf.esp(UX - 1, yU)
    m = Part("X2", "linkm", "A", "هدر نری ۱×۸ (پایه‌ی بلند رو به پایین)")
    for i, (n, net) in enumerate(ESP_LEFT):
        m.pin(n, UX + 1, yU + i, net)
    for i, (n, net) in enumerate(ESP_RIGHT):
        m.pin(n, UX + 8, yU + i, net)
    for x in (UX + 1, UX + 8):
        m.body(x - 0.5, yU - 0.5, x + 0.5, yU + 7.5, 0, 2.5, color="#222", label="header spacer")
    conns = []
    for i in range(8):
        conns.append(dict(kind="bridge", net=ESP_LEFT[i][1], side="B", path=[(UX, yU + i), (UX + 1, yU + i)]))
        conns.append(dict(kind="bridge", net=ESP_RIGHT[i][1], side="B", path=[(UX + 9, yU + i), (UX + 8, yU + i)]))
    return [e, m], conns


def chiral_ok(o):
    """The modules come with their male header soldered (plastic under the module), so they can
    only sit components up. Seen from above with the pin row at the bottom edge and the print
    readable, the first pin (VDD / VIN) is on the left — assumed, check it on yours."""
    vert, sgn, rev = o & 1, (-1 if o & 2 else 1), bool(o & 4)
    return rev == ((sgn == 1) != bool(vert))


def module_row(p, names, x, y, o, along_mm, across_mm, edge_mm, socket, color, label, chip):
    """A module on its own 1xN male header (2.5 mm plastic under it). socket: plugged into a 1xN
    female socket on the board (8.5 mm), else its header pins soldered straight into the board.
    o: 0..7 — bit 0: row along y (else x), bit 1: the module lies towards -x / -y (else +),
    bit 2: pin order reversed (see chiral_ok)."""
    vert = o & 1
    sgn = -1 if o & 2 else 1
    if o & 4:
        names = names[::-1]
    n = len(names)
    for i, (nm, net) in enumerate(names):
        p.pin(nm, x + (0 if vert else i), y + (i if vert else 0), net)
    a0, a1 = -0.5, n - 0.5
    m0 = (n - 1) / 2 - along_mm / P / 2
    m1 = (n - 1) / 2 + along_mm / P / 2
    c0, c1 = sorted((sgn * -edge_mm / P, sgn * (across_mm - edge_mm) / P))

    def box(al0, al1, ac0, ac1):
        if vert:
            return x + ac0, y + al0, x + ac1, y + al1
        return x + al0, y + ac0, x + al1, y + ac1
    z = 0.0
    if socket:
        p.body(*box(a0, a1, -0.5, 0.5), 0, GAP, color="#222", label="socket 1x%d" % n)
        z = GAP
    p.body(*box(a0, a1, -0.5, 0.5), z, z + 2.5, color="#333", label="module pins")
    z += 2.5
    p.body(*box(m0, m1, c0, c1), z - 0.5, z, color=color, label="(0.5 mm kept free under " + label + ")")
    p.body(*box(m0, m1, c0, c1), z, z + 1.6, color=color, label=label, top=True)
    cc = (c0 + c1) / 2
    p.body(*box((n - 1) / 2 - chip / 2, (n - 1) / 2 + chip / 2, cc - chip / 2, cc + chip / 2),
           z + 1.6, z + 2.8, color="#111", label=label + " chip")
    p.orient = dict(vert=vert, sgn=sgn, rev=bool(o & 4), socket=socket)
    return p


def ads2(x, y, o):
    p = Part("M1", "ads", "A", "ADS1115")
    names = [("VDD", V33), ("GND", GND), ("SCL", "I2C_SCL"), ("SDA", "I2C_SDA"), ("ADDR", GND), ("ALRT", None),
             ("A0", "LDR"), ("A1", "VBAT_SENSE"), ("A2", "TOUCH_BACK"), ("A3", GND)]
    return module_row(p, names, x, y, o, 28.3, 18.0, 1.3, True, "#1f5fbf", "ADS1115", 3.0 / P)


def bmi2(x, y, o):
    """o 0..15: o % 8 as module_row; 0..7 its header soldered into the board, 8..15 in a socket"""
    p = Part("M2", "bmi", "A", "BMI160")
    names = [("VIN", None), ("3V3", V33), ("GND", GND), ("SCL", "I2C_SCL"), ("SDA", "I2C_SDA"), ("CS", V33),
             ("SAO", V33)]
    return module_row(p, names, x, y, o % 8, 18.0, 13.0, 1.2, o >= 8, "#6b2fa0", "BMI160", 1.2 / P)


def to220_low(ref, side, x, y, o, nets):
    """IRLZ44N lying flat on the board: legs bent 90 deg right where they leave the body, the body
    (10.4 x 4.5 mm, 15.9 mm long with the tab) on the board, metal back up.
    o: 0 row along x, body towards +y; 1 towards -y; 2 row along y, body towards +x; 3 towards -x"""
    p = Part(ref, "to220", side, "IRLZ44N", "IRLZ44N")
    o = int(o) % 4
    along_x = o < 2
    dx, dy = (1, 0) if along_x else (0, 1)
    for i, n in enumerate("GDS"):
        p.pin(n, x + dx * i, y + dy * i, nets[n])
    cx, cy = x + dx, y + dy
    a = 10.4 / P / 2
    start, length = 0.9, 15.9 / P
    sgn = 1 if o in (0, 2) else -1
    if along_x:
        y0 = cy + sgn * start
        p.body(cx - a, y0, cx + a, y0 + sgn * length, 0.2, 4.7, shape="to220f", color="#151515", label="IRLZ44N")
    else:
        x0 = cx + sgn * start
        p.body(x0, cy - a, x0 + sgn * length, cy + a, 0.2, 4.7, shape="to220f", color="#151515", label="IRLZ44N")
    p.bodies[-1]["dir"] = o
    return p


MOVABLE = {  # ref: sides it may go on
    "M1": "A", "M2": "A", "Q2": "A", "C1": "AB", "SW1": "AB", "SW2": "AB", "LDR1": "AB",
    "D1": "A", "D2": "A", "Q1": "A", "C2": "A",
    "R1": "A", "R2": "A", "R3": "A", "R4": "A", "R5": "A", "R6": "A", "R7": "A",
}
ORDER = ["M1", "C1", "Q2", "M2", "SW1", "SW2", "LDR1", "D1", "Q1", "D2", "C2", "R1", "R2", "R3", "R4", "R5", "R6", "R7"]
SIDE_B_COST = 4.0
FROZEN = set()  # parts already soldered: the search leaves them where they are (see "_frozen" in a placement)


def hs_of(ref):
    if ref == "M1":
        return tuple(o for o in range(8) if chiral_ok(o))
    if ref == "M2":
        return tuple(o for o in range(16) if chiral_ok(o % 8))
    if ref == "Q2" or ref[0] in "RD":
        return (0, 1, 2, 3)   # R / D: 0, 1 lying along x / y; 2, 3 standing (hairpin) along x / y
    return (True, False)


def make(ref, side, x, y, h):
    if ref == "M1": return ads2(x, y, h)
    if ref == "M2": return bmi2(x, y, h)
    if ref == "Q2": return to220_low("Q2", side, x, y, h, {"G": "GATE", "D": "SPK_N", "S": GND})
    if ref[0] == "R" and h in (2, 3):
        nets = RES_NETS[ref]
        return perf.res_up(ref, side, x, y, h == 2, nets[0], nets[1])
    if ref == "D1" and h in (2, 3):
        return perf.diode_up("D1", side, x, y, h == 2, "SPK_N", V5, "1N5819", 2.7, 5.2)
    if ref == "D2" and h in (2, 3):
        return perf.diode_up("D2", side, x, y, h == 2, "MOT_N", V33, "1N4148", 1.9, 4.0)
    if ref == "D2" and h in (4, 5):  # span 2 along y; 4: K (band) at y, 5: K at y + 2
        return perf.diode_flat("D2", side, x, y + (2 if h == 5 else 0), False, "MOT_N", V33, "1N4148", 1.9, 4.0,
                               span=-2 if h == 5 else 2)
    if ref[0] == "R" and h in (4, 5):  # lying along y, span 4; 5: the two leads swapped
        nets, val = RES_NETS[ref]
        return res_flat(ref, side, x, y, False, nets[::-1] if h == 5 else nets, val)
    if ref[0] in "RD":
        h = (h == 0)
    return perf.make(ref, side, x, y, h)


RES_NETS = {"R1": (("SPK_PWM", "GATE"), "100R"), "R2": (("GATE", GND), "10k"), "R3": (("MOT_PWM", "BASE"), "1k"),
            "R4": (("LDR", GND), "10k"), "R5": (("VBAT", "VBAT_SENSE"), "100k"), "R6": (("VBAT_SENSE", GND), "100k"),
            "R7": (("ESP_RX", V33), "10k")}


def fixed_pads(W, H, yU):
    want = {("PROG", "TX"): (0, yU + 1), ("PROG", "RX"): (0, yU + 2), ("MIC", "WS"): (0, yU + 3),
            ("MIC", "SD"): (0, yU + 4), ("TOUCH HEAD", "OUT"): (W - 1, yU + 2), ("MIC", "SCK"): (W - 1, yU + 5)}
    return {i: want[(g, lab)] for i, (g, lab, net) in enumerate(ALL_PADS) if (g, lab) in want}


class Stack:
    def __init__(self, W, H, yU):
        self.W, self.H, self.yU = W, H, yU

    def base(self):
        b = Board(self.W, self.H)
        b.add(link(self.yU))
        return b

    def build(self, c):
        b = self.base()
        for ref in ORDER:
            if ref in c:
                b.add(make(ref, *c[ref]))
        if "pads" in c:
            for i, (g, label, net) in enumerate(ALL_PADS):
                x, y = c["pads"][i]
                b.add(pad("J%d" % (i + 1), x, y, net, "%s %s" % (g, label), g))
        return b

    def pad_ok(self, b):
        taken = set(b.holes()) | set(b.covered("A")) | set(b.covered("B"))
        skyB = b.sky("B")
        return [h for h in perimeter(b.W, b.H) if h not in taken and h not in skyB]

    def place_pads(self, c, rng):
        b = self.build({k: v for k, v in c.items() if k != "pads"})
        fx = fixed_pads(self.W, self.H, self.yU)
        if any(h in b.holes() or h in b.covered("B") for h in fx.values()):
            return None
        free = [h for h in self.pad_ok(b) if h not in fx.values()]
        if len(free) < len(ALL_PADS) - len(fx):
            return None
        k = rng.randrange(len(free))
        out = []
        for i in range(len(ALL_PADS)):
            if i in fx:
                out.append(fx[i])
            else:
                out.append(free[k % len(free)])
                k += 1
        return out

    def random_state(self, rng):
        W, H = self.W, self.H
        fx = set(fixed_pads(W, H, self.yU).values())
        ring = set(perimeter(W, H))
        b = self.base()
        c = {}
        for ref in ORDER:
            keep = fx if ref == "M1" else fx | ring
            opts = [(s, x, y, h) for s in MOVABLE[ref] for x in range(W) for y in range(H) for h in hs_of(ref)]
            rng.shuffle(opts)
            for o in opts:
                p = make(ref, *o)
                if fits(b, p, keep):
                    c[ref] = o
                    b.add(p)
                    break
            else:
                return None
        if b.problems():
            return None
        c["pads"] = self.place_pads(c, rng)
        return c if c["pads"] else None

    def evaluate(self, c):
        if c is None:
            return None
        b = self.build(c)
        if b.problems():
            return None
        conns, cost = route_mix(b)
        failed = [x["net"] for x in conns if x["kind"] == "fail"]
        side_b = sum(1 for r in ORDER if c[r][0] == "B")
        return cost + 3.0 * group_cost(c) + SIDE_B_COST * side_b, conns, failed

    def mutate(self, c, rng):
        W, H = self.W, self.H
        n = dict(c)
        r = rng.random()
        fx = fixed_pads(W, H, self.yU)
        if r < 0.25:
            pads = list(n["pads"])
            movable = [i for i in range(len(pads)) if i not in fx]
            i = rng.choice(movable)
            if rng.random() < 0.5:
                j = rng.choice(movable)
                pads[i], pads[j] = pads[j], pads[i]
            else:
                b = self.build({k: v for k, v in n.items() if k != "pads"})
                free = [h for h in self.pad_ok(b) if h not in pads]
                if not free:
                    return None
                pads[i] = rng.choice(free)
            n["pads"] = pads
        elif r < 0.33:
            i, j = rng.sample([r for r in ("R1", "R2", "R3", "R4", "R5", "R6", "R7") if r not in FROZEN], 2)
            n[i], n[j] = n[j], n[i]
        else:
            ref = rng.choice([r for r in ORDER if r not in FROZEN])
            side, x, y, h = n[ref]
            q = rng.random()
            if q < 0.12:
                side = rng.choice(MOVABLE[ref])
            elif q < 0.27:
                h = rng.choice(hs_of(ref))
                if ref[0] in "RD" and rng.random() < 0.5 and isinstance(n[ref][3], int):
                    h = n[ref][3] ^ 2   # stand it up / lay it down in place
            elif q < 0.37:
                x, y = rng.randrange(0, W), rng.randrange(0, H)
            else:
                x += rng.randint(-2, 2)
                y += rng.randint(-2, 2)
            n[ref] = (side, x, y, h)
        return n

    def anneal(self, iters, seed=1, start=None, T0=15.0, save=None, tlimit=None, verbose=False):
        import time as _t
        t0 = _t.time()
        rng = random.Random(seed)
        cur = None
        if start is not None:
            ev = self.evaluate(start)
            if ev:
                cur = (ev[0], start, ev[1], ev[2])
        tries = 0
        while cur is None:
            c = self.random_state(rng)
            tries += 1
            ev = self.evaluate(c)
            if ev:
                cur = (ev[0], c, ev[1], ev[2])
            if tries > 3000:
                return None
        best = cur
        for t in range(iters):
            if tlimit and _t.time() - t0 > tlimit:
                break
            T = T0 * (1 - t / iters) ** 2 + 0.2
            n = self.mutate(cur[1], rng)
            ev = self.evaluate(n)
            if not ev:
                continue
            d = ev[0] - cur[0]
            if d <= 0 or rng.random() < math.exp(-d / T):
                cur = (ev[0], n, ev[1], ev[2])
                if cur[0] < best[0]:
                    best = cur
                    if verbose:
                        print("  %d: %.1f %s" % (t, best[0], best[3]), file=sys.stderr, flush=True)
                    if save:
                        json.dump(best[1], open(save, "w"))
        return best


def load(path):
    c = json.load(open(path))
    meta = c.pop("_board", None)
    FROZEN.update(c.pop("_frozen", []))
    c = {k: (tuple(v) if k != "pads" else [tuple(p) for p in v]) for k, v in c.items()}
    return c, meta
