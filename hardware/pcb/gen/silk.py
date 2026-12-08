"""Silkscreen for the routed board: part outlines, values, polarity, every wire pad's name.

Text is placed automatically where it covers no pad, no other text and stays on the board.
Run after make_pcb.py (it is idempotent: old silk is removed first).
"""
import math

import pcbnew

import design as D
import make_pcb as M

SH = 0.75        # text height (mm)
SW = 0.15        # text stroke
LW = 0.15        # line width
CHAR = 0.68      # character advance as a share of the height (KiCad stroke font, roughly)

SHORT = {"VDD": "V+", "BOOST IN+": "IN+", "BOOST OUT+": "OUT+", "SW-a": "SW", "SW-b": "SW", "BAT+": "BAT+"}
GROUP_TITLE = {"POWER": "BOOST / SWITCH / BATTERY", "TOUCH HEAD": "TOUCH HEAD", "TOUCH BACK": "TOUCH BACK"}


def V(x, y):
    return M.V(x, y)


class Silk:
    def __init__(self, board):
        self.b = board
        self.boxes = {"F": [], "B": []}     # taken areas (x0, y0, x1, y1)
        self.pads = []
        for p in D.PARTS:
            for pd in p.pads:
                r = pd["size"] / 2 + 0.2
                self.pads.append((pd["x"] - r, pd["y"] - r, pd["x"] + r, pd["y"] + r))

    def layer(self, side):
        return pcbnew.F_SilkS if side == "F" else pcbnew.B_SilkS

    def line(self, side, x0, y0, x1, y1, w=LW):
        s = pcbnew.PCB_SHAPE(self.b)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(V(x0, y0)); s.SetEnd(V(x1, y1))
        s.SetLayer(self.layer(side)); s.SetWidth(pcbnew.FromMM(w))
        self.b.Add(s)

    def rect(self, side, x0, y0, x1, y1, w=LW):
        m = 0.25   # outlines of parts that hang over the edge stop just inside it
        x0, x1 = max(x0, D.BX0 + m), min(x1, D.BX1 - m)
        y0, y1 = max(y0, D.BY0 + m), min(y1, D.BY1 - m)
        for a, b_, c, d in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)):
            self.line(side, a, b_, c, d, w)

    def circle(self, side, cx, cy, r, w=LW):
        s = pcbnew.PCB_SHAPE(self.b)
        s.SetShape(pcbnew.SHAPE_T_CIRCLE)
        s.SetCenter(V(cx, cy)); s.SetEnd(V(cx + r, cy))
        s.SetLayer(self.layer(side)); s.SetWidth(pcbnew.FromMM(w))
        self.b.Add(s)

    def box_of(self, text, x, y, h, vertical):
        w = len(text) * h * CHAR
        if vertical:
            return (x - h / 2, y - w / 2, x + h / 2, y + w / 2)
        return (x - w / 2, y - h / 2, x + w / 2, y + h / 2)

    def free(self, side, box, avoid_pads=True):
        x0, y0, x1, y1 = box
        if x0 < D.BX0 + 0.25 or x1 > D.BX1 - 0.25 or y0 < D.BY0 + 0.25 or y1 > D.BY1 - 0.25:
            return False
        lst = self.boxes[side] + (self.pads if avoid_pads else [])
        for a in lst:
            if x0 < a[2] and a[0] < x1 and y0 < a[3] and a[1] < y1:
                return False
        return True

    def text(self, side, s, x, y, h=SH, vertical=False, force=False, bold=False):
        h = max(h, 0.7)                     # the board's (and most fabs') smallest legible text
        box = self.box_of(s, x, y, h, vertical)
        if not force and not self.free(side, box):
            return False
        t = pcbnew.PCB_TEXT(self.b)
        t.SetText(s)
        t.SetPosition(V(x, y))
        t.SetLayer(self.layer(side))
        t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(h), pcbnew.FromMM(h)))
        t.SetTextThickness(pcbnew.FromMM(max(0.15, SW * (1.4 if bold else 1.0) * h / SH)))
        if vertical:
            t.SetTextAngle(pcbnew.EDA_ANGLE(90, pcbnew.DEGREES_T))
        if side == "B":
            t.SetMirrored(True)
        self.b.Add(t)
        g = 0.1
        self.boxes[side].append((box[0] - g, box[1] - g, box[2] + g, box[3] + g))
        return True

    def text_near(self, side, s, x, y, r, h=SH, prefer=("r", "l", "u", "d")):
        """put s next to a pad at (x, y) of radius r; tries sides and small shifts"""
        w = len(s) * h * CHAR
        cands = []
        for d in prefer:
            for k in (0.0, 0.5, -0.5, 1.0, -1.0):
                if d == "r":
                    cands.append((x + r + 0.25 + w / 2, y + k, False))
                elif d == "l":
                    cands.append((x - r - 0.25 - w / 2, y + k, False))
                elif d == "u":
                    cands.append((x + k, y - r - 0.2 - h / 2, False))
                elif d == "d":
                    cands.append((x + k, y + r + 0.2 + h / 2, False))
                elif d == "vr":
                    cands.append((x + r + 0.2 + h / 2, y + k, True))
                elif d == "vl":
                    cands.append((x - r - 0.2 - h / 2, y + k, True))
        for cx, cy, vert in cands:
            if self.text(side, s, cx, cy, h, vert):
                return True
        return False


def clear_silk(board):
    for d in list(board.GetDrawings()):
        if d.GetLayer() in (pcbnew.F_SilkS, pcbnew.B_SilkS):
            board.Remove(d)


def part(ref):
    return [p for p in D.PARTS if p.ref == ref][0]


def add(board):
    clear_silk(board)
    S = Silk(board)
    missing = []

    # ---- front: ESP32 sockets, BMI160, C2, a camera arrow ------------------------------------
    for ref in ("X1", "X2"):
        bd = part(ref).bodies[0]
        S.rect("F", bd["x0"] - 0.1, bd["y0"] - 0.1, bd["x1"] + 0.1, bd["y1"] + 0.1)
    esp = part("U1").bodies[0]
    top = max(esp["y0"], D.BY0 + 0.3)   # the module hangs a little over the top edge
    for x0, y0, x1, y1 in ((esp["x0"], top, esp["x1"], top), (esp["x0"], top, esp["x0"], top + 4),
                           (esp["x1"], top, esp["x1"], top + 4)):
        S.line("F", x0, y0, x1, y1, 0.2)
    S.text("F", "ESP32-S3-CAM", 9.5, 5.55, 0.85, force=True, bold=True)
    S.text("F", "camera this end", 9.5, 6.75, 0.75, force=True)
    S.text("F", "RST TX RX 19 20 IO0 GND 3V3", 6.3, 30.48, 0.7, vertical=True)
    S.text("F", "41 40 39 38 47 14 GND 5V", 24.2, 30.48, 0.7, vertical=True) or None
    bmi = [b for b in part("M2").bodies if b["label"] == "BMI160"][0]
    S.rect("F", bmi["x0"], bmi["y0"], bmi["x1"], bmi["y1"])
    S.text("F", "BMI160  chip up", 15.4, 24.6, 0.8, force=True)
    S.text("F", "C2", 24.13, 38.1 - 0.05, 0.6, force=True)

    # ---- back: outlines, refs, values, polarity -------------------------------------------
    for p in D.PARTS:
        if p.side != "B" or p.kind == "wire":
            continue
        for bd in p.bodies:
            if bd["h0"] >= 10.9 and p.ref == "M1" and bd["label"] == "ADS1115":
                # the module floats above: dashed outline
                x0, y0, x1, y1 = bd["x0"] + 0.2, bd["y0"] + 0.2, bd["x1"] - 0.2, bd["y1"] - 0.2
                n = 24
                for i in range(n):
                    if i % 2 == 0:
                        S.line("B", x0 + (x1 - x0) * i / n, y1, x0 + (x1 - x0) * (i + 1) / n, y1, 0.12)
                continue
            if bd["h0"] >= 10.0 or bd["label"].endswith("chip"):
                continue
            if bd["round"]:
                S.circle("B", (bd["x0"] + bd["x1"]) / 2, (bd["y0"] + bd["y1"]) / 2, (bd["x1"] - bd["x0"]) / 2)
            else:
                S.rect("B", bd["x0"], bd["y0"], bd["x1"], bd["y1"])

    def label(ref, s, x, y, h=0.7, v=False):
        if not S.text("B", s, x, y, h, v):
            if not S.text_near("B", s, x, y, 0.0, h, prefer=("r", "l", "u", "d", "vr", "vl")):
                missing.append("%s: %s" % (ref, s))

    def anywhere(s, x0, y0, x1, y1, h=0.7):
        """first free spot in a region, scanning from its centre outwards"""
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        spots = [(x0 + i * 0.25, y0 + j * 0.25) for i in range(int((x1 - x0) / 0.25) + 1)
                 for j in range(int((y1 - y0) / 0.25) + 1)]
        spots.sort(key=lambda p: (p[0] - cx) ** 2 + 4 * (p[1] - cy) ** 2)
        for x, y in spots:
            if S.text("B", s, x, y, h):
                return True
        return False

    if not S.text("B", "ADS1115 (on 1x10 socket)", 15.24, 19.6, 0.75):
        anywhere("ADS1115 module", 3, 4.5, 28, 18) or anywhere("ADS1115", 3, 4.5, 28, 18) or missing.append("M1")
    for p in D.PARTS:
        if p.side != "B" or p.kind in ("wire", "ads"):
            continue
        xs = [pd["x"] for pd in p.pads]
        ys = [pd["y"] for pd in p.pads]
        cx, cy = sum(xs) / len(xs), sum(ys) / len(ys)
        s = "%s %s" % (p.ref, p.value.split(" ")[0])
        if p.kind == "button":
            s = "%s %s" % (p.ref, p.value.split(" ")[0])
        if p.kind == "ecap":
            s = "C1 470uF"
        placed = S.text_near("B", s, cx, cy, 1.0, 0.65, prefer=("d", "u", "r", "l", "vr", "vl"))
        if not placed:
            placed = S.text_near("B", p.ref, cx, cy, 1.0, 0.65, prefer=("d", "u", "r", "l", "vr", "vl"))
        if not placed:   # crowded: just the ref, right above the part, over nothing but its own pads' gap
            x, y = cx, min(ys) - 1.45
            placed = S.free("B", S.box_of(p.ref, x, y, 0.7, False), avoid_pads=False) and \
                S.text("B", p.ref, x, y, 0.7, force=True)
        if not placed:
            missing.append(p.ref)
    # polarity marks
    c1 = part("C1").pads[0]
    S.text("B", "+", c1["x"] - 1.7, c1["y"], 1.0, force=True, bold=True)
    for ref in ("D1", "D2"):
        k = part(ref).pads[0]
        S.text_near("B", "K", k["x"], k["y"], 0.9, 0.6, prefer=("u", "l", "r", "d"))
    q2 = part("Q2")
    for pd in q2.pads:
        S.text("B", pd["name"], pd["x"] - 1.75, pd["y"], 0.65, force=True)
    S.line("B", q2.bodies[0]["x1"] - 0.6, q2.bodies[0]["y0"] + 0.3, q2.bodies[0]["x1"] - 0.6, q2.bodies[0]["y1"] - 0.3, 0.3)
    q1 = part("Q1")
    for pd in q1.pads:
        S.text("B", pd["name"], pd["x"], pd["y"] - 1.25, 0.6, force=True)

    # ---- wire pads: every pad's name on BOTH sides, group names on the back ----------------
    groups = {}
    for p in D.PARTS:
        if p.kind == "wire":
            groups.setdefault(p.group, []).append(p)
    # the power column sits tight against the ESP socket: its names go on the back, level with
    # each pad, in the gap between two socket pins
    for p in groups.pop("POWER", []):
        pd = p.pads[0]
        s = SHORT.get(pd["name"], pd["name"])
        w = len(s) * 0.7 * CHAR
        x = pd["x"] + pd["size"] / 2 + 0.2 + w / 2
        if S.free("B", S.box_of(s, x, pd["y"], 0.7, False), avoid_pads=False):
            S.text("B", s, x, pd["y"], 0.7, force=True)
        else:
            missing.append("POWER %s (B)" % s)
    for g, ps in groups.items():
        for p in ps:
            pd = p.pads[0]
            s = SHORT.get(pd["name"], pd["name"])
            if g == "TOUCH HEAD" and s == "OUT":   # no room for the group's title: the pad says it
                s = "HEAD"
            r = pd["size"] / 2
            edge_l, edge_r = pd["x"] < 5, pd["x"] > 26
            pref = ("r", "u", "d", "l") if edge_l else (("l", "u", "d", "r") if edge_r else ("u", "d", "r", "l"))
            for side in ("B", "F"):
                if not S.text_near(side, s, pd["x"], pd["y"], r, 0.7, prefer=pref + ("vr", "vl")):
                    missing.append("%s %s (%s)" % (g, s, side))
        xs = [q.pads[0]["x"] for q in ps]
        ys = [q.pads[0]["y"] for q in ps]
        title = GROUP_TITLE.get(g, g)
        if max(xs) - min(xs) < 0.1:   # a column: title along it
            x = xs[0]
            off = 1.9 if x < 15 else -1.9
            ok = False
            for t in (title, title.split(" ")[-1]) if " " in title else (title,):
                for dx in (off, off * 1.45, off * 2.0, off * 2.5):
                    if S.text("B", t, x + dx, (min(ys) + max(ys)) / 2, 0.75, vertical=True, bold=True):
                        ok = True
                        break
                if ok:
                    break
            if not ok and g != "TOUCH HEAD":
                missing.append("title " + g)
        else:
            ok = False
            for dy in (-1.9, -2.6, -3.3):
                if S.text("B", title, (min(xs) + max(xs)) / 2, ys[0] + dy, 0.75, bold=True):
                    ok = True
                    break
            if not ok:
                missing.append("title " + g)

    # ---- board name ---------------------------------------------------------------------------
    for y in (30.4, 37.0, 21.2):
        if S.text("B", "DESK COMPANION rev %s" % D.REV, 15.0, y, 0.8, bold=True):
            break
    S.text("F", "FRONT", 15.24, 41.0, 0.8) or S.text("F", "FRONT", 15.24, 18.0, 0.8)
    return missing


if __name__ == "__main__":
    b = pcbnew.LoadBoard(M.BOARD_FILE)
    miss = add(b)
    pcbnew.SaveBoard(M.BOARD_FILE, b)
    print("silk done; not placed:", miss or "none")
