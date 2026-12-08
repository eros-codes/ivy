"""Builds the KiCad board from design.py, routes it with Freerouting and pours ground.

    python3 make_pcb.py            place + route + finish (one go)
    python3 make_pcb.py place      unrouted board only

Needs KiCad's python module (pcbnew, KiCad 7 or newer) and Java for Freerouting
(FREEROUTING=/path/to/freerouting.jar).
"""
import math
import os
import re
import subprocess
import sys

import pcbnew

import design as D

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BOARD_FILE = os.path.join(ROOT, D.PROJECT + ".kicad_pcb")
FREEROUTING = os.environ.get("FREEROUTING", "freerouting-1.9.0.jar")
WORK = os.environ.get("ROUTE_WORK", "/tmp/route")

OX, OY = 100.0, 100.0          # where the board sits on the KiCad page
R = D.RULES


def mm(v):
    return pcbnew.FromMM(v)


def V(x, y):
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


# ------------------------------------------------------------------ board --
def new_board():
    b = pcbnew.BOARD()
    b.SetFileName(BOARD_FILE)
    b.SetCopperLayerCount(2)
    ds = b.GetDesignSettings()
    ds.SetBoardThickness(mm(R["board_t"]))
    nc = ds.m_NetSettings.m_DefaultNetClass
    nc.SetClearance(mm(R["clearance"]))
    nc.SetTrackWidth(mm(R["track"]))
    nc.SetViaDiameter(mm(R["via_d"]))
    nc.SetViaDrill(mm(R["via_drill"]))
    ds.m_MinClearance = mm(R["clearance"])
    ds.m_TrackMinWidth = mm(R["track"])
    ds.m_ViasMinSize = mm(R["via_d"])
    ds.m_MinThroughDrill = mm(R["via_drill"])
    ds.m_ViasMinAnnularWidth = mm(0.2)
    ds.m_CopperEdgeClearance = mm(R["edge"])
    ds.m_HoleClearance = mm(0.3)
    ds.m_HoleToHoleMin = mm(0.5)
    ds.m_SilkClearance = mm(0.0)
    ds.m_MinSilkTextHeight = mm(0.7)
    ds.m_MinSilkTextThickness = mm(0.12)
    return b


def outline(b):
    r = D.CORNER
    x0, y0, x1, y1 = D.BX0, D.BY0, D.BX1, D.BY1

    def seg(a, c):
        s = pcbnew.PCB_SHAPE(b)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(V(*a)); s.SetEnd(V(*c))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1))
        b.Add(s)

    def arc(cx, cy, sx, sy):
        s = pcbnew.PCB_SHAPE(b)
        s.SetShape(pcbnew.SHAPE_T_ARC)
        s.SetCenter(V(cx, cy)); s.SetStart(V(sx, sy))
        s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(90, pcbnew.DEGREES_T))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1))
        b.Add(s)
    seg((x0 + r, y0), (x1 - r, y0)); seg((x1, y0 + r), (x1, y1 - r))
    seg((x1 - r, y1), (x0 + r, y1)); seg((x0, y1 - r), (x0, y0 + r))
    arc(x1 - r, y0 + r, x1 - r, y0); arc(x1 - r, y1 - r, x1, y1 - r)
    arc(x0 + r, y1 - r, x0 + r, y1); arc(x0 + r, y0 + r, x0, y0 + r)


SHAPES = {"circle": pcbnew.PAD_SHAPE_CIRCLE, "rect": pcbnew.PAD_SHAPE_RECT, "oval": pcbnew.PAD_SHAPE_OVAL}


def add_parts(b, nets):
    for p in D.PARTS:
        fp = pcbnew.FOOTPRINT(b)
        fp.SetReference(p.ref)
        fp.SetValue(p.value)
        fp.SetFPID(pcbnew.LIB_ID("desk_companion", "%s_%s" % (p.kind, p.ref)))
        xs = [pd["x"] for pd in p.pads]
        ys = [pd["y"] for pd in p.pads]
        cx, cy = (min(xs) + max(xs)) / 2 if xs else 0, (min(ys) + max(ys)) / 2 if ys else 0
        if p.ref == "U1":
            bd = p.bodies[0]
            cx, cy = (bd["x0"] + bd["x1"]) / 2, (bd["y0"] + bd["y1"]) / 2
        b.Add(fp)
        fp.SetPosition(V(cx, cy))
        sg = -1 if p.side == "B" else 1
        for pd in p.pads:
            pad = pcbnew.PAD(fp)
            pad.SetAttribute(pcbnew.PAD_ATTRIB_PTH)
            pad.SetShape(SHAPES[pd["shape"]])
            if pd["shape"] == "oval":
                pad.SetSize(pcbnew.VECTOR2I(mm(pd["size"]), mm(2.0)))
            else:
                pad.SetSize(pcbnew.VECTOR2I(mm(pd["size"]), mm(pd["size"])))
            pad.SetDrillSize(pcbnew.VECTOR2I(mm(pd["drill"]), mm(pd["drill"])))
            pad.SetLayerSet(pad.PTHMask())
            pad.SetNumber(pd["num"])
            fp.Add(pad)
            pad.SetPos0(pcbnew.VECTOR2I(mm(sg * (pd["x"] - cx)), mm(pd["y"] - cy)))
            pad.SetDrawCoord()
            if pd["net"]:
                pad.SetNet(nets[pd["net"]])
        if p.side == "B":
            fp.Flip(fp.GetPosition(), True)
        fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        if p.ref == "U1":
            fp.SetAttributes(pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_BOARD_ONLY)


def place():
    b = new_board()
    nets = {}
    for name in sorted(D.nets()):
        ni = pcbnew.NETINFO_ITEM(b, name)
        b.Add(ni)
        nets[name] = ni
    add_parts(b, nets)
    outline(b)
    pads = {p.ref: p.pads[0] for p in D.PARTS if p.kind == "wire"}
    for a, c, w in D.JUMPERS:
        pa, pc = pads[a], pads[c]
        assert pa["net"] == pc["net"], (a, c)
        for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
            t = pcbnew.PCB_TRACK(b)
            t.SetStart(V(pa["x"], pa["y"])); t.SetEnd(V(pc["x"], pc["y"]))
            t.SetWidth(mm(w)); t.SetLayer(layer); t.SetNet(nets[pa["net"]])
            b.Add(t)
    tb = b.GetTitleBlock()
    tb.SetTitle("Desk Companion - main board")
    tb.SetRevision(D.REV)
    tb.SetComment(0, "2 layers, 1.6 mm FR4, 1 oz. Min track/gap 0.3/0.3 mm, min drill 0.6 mm (vias).")
    b._nets = nets
    return b


# ---------------------------------------------------------------- routing --
def dsn_with_classes(text, route_gnd=False):
    groups = {}
    for net in D.nets():
        groups.setdefault(D.WIDTH.get(net, R["track"]), []).append(net)
    m = re.search(r"\(class kicad_default.*?\n    \)\n", text, re.S)
    via = re.search(r"\(use_via ([^)]+)\)", m.group(0)).group(1)
    blocks = []
    clr = int(R["clearance"] * 1000 + 20)     # a little margin for Freerouting's rounding
    for w, ns in sorted(groups.items()):
        names = " ".join('"%s"' % n for n in sorted(ns))
        blocks.append('    (class w%d %s\n      (circuit (use_via %s))\n      (rule (width %d) (clearance %d))\n    )\n'
                      % (int(w * 1000), names, via, int(w * 1000), clr))
    blocks = [bl for bl in blocks if re.search(r'^    \(class w\d+ "', bl)]
    text = text[:m.start()] + "".join(blocks) + text[m.end():]
    if not route_gnd:
        # GND is not routed: both copper layers get a GND pour afterwards
        text = re.sub(r"\n\s*\(net \"?GND\"?\s*\(pins[^)]*\)\s*\)", "", text)
        text = text.replace('"GND" ', '').replace(' "GND"', '')
    # global clearance rule too
    text = re.sub(r"\(rule\s*\(width \d+\)\s*\(clearance [\d.]+\)", "(rule (width %d) (clearance %d)"
                  % (int(R["track"] * 1000), clr), text, count=1)
    return text


def import_ses(board, ses_path):
    for t in list(board.GetTracks()):
        board.Remove(t)
    from sexp import parse

    def find(node, key):
        return [c for c in node if isinstance(c, list) and c and c[0] == key]

    def unq(s):
        return s[1:-1] if s.startswith('"') else s
    root = parse(open(ses_path).read())
    routes = find(root, "routes")[0]
    res = find(routes, "resolution")[0]
    div = float(res[2])
    nets = board._nets
    layers = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu}

    def P(xs, ys):
        return pcbnew.VECTOR2I(int(round(float(xs) / div * 1000)), int(round(-float(ys) / div * 1000)))
    nt = nv = 0
    for net in find(find(routes, "network_out")[0], "net"):
        ni = nets[unq(net[1])]
        for wire in find(net, "wire"):
            path = find(wire, "path")[0]
            layer, width, pts = layers[unq(path[1])], float(path[2]) / div * 1000, path[3:]
            for i in range(0, len(pts) - 2, 2):
                t = pcbnew.PCB_TRACK(board)
                t.SetStart(P(pts[i], pts[i + 1])); t.SetEnd(P(pts[i + 2], pts[i + 3]))
                t.SetWidth(int(round(width))); t.SetLayer(layer); t.SetNet(ni)
                board.Add(t)
                nt += 1
        for via in find(net, "via"):
            v = pcbnew.PCB_VIA(board)
            v.SetPosition(P(via[2], via[3]))
            v.SetDrill(mm(R["via_drill"])); v.SetWidth(mm(R["via_d"]))
            v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
            v.SetNet(ni)
            board.Add(v)
            nv += 1
    return nt, nv


def route(board, passes=100, via_cost=50, route_gnd=False):
    os.makedirs(WORK, exist_ok=True)
    dsn = os.path.join(WORK, "board.dsn")
    ses = os.path.join(WORK, "board.ses")
    if os.path.exists(ses):
        os.remove(ses)
    pcbnew.ExportSpecctraDSN(board, dsn)
    with open(dsn) as f:
        text = dsn_with_classes(f.read(), route_gnd)
    with open(dsn, "w") as f:
        f.write(text)
    if "1.9" in FREEROUTING:
        cmd = ["xvfb-run", "-a", "java", "-jar", FREEROUTING, "-de", dsn, "-do", ses, "-mp", str(passes)]
    else:
        cmd = ["java", "-jar", FREEROUTING, "--gui.enabled=false", "--router.via_costs=%d" % via_cost,
               "--router.max_passes=%d" % passes, "--router.job_timeout=%s" % os.environ.get("FR_TIMEOUT", "00:03:00"),
               "--usage_and_diagnostic_data.disable_analytics=true", "--profile.allow_telemetry=false",
               "-de", dsn, "-do", ses, "-mp", str(passes)]
    with open(os.path.join(WORK, "freerouting.log"), "w") as log:
        subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=1500, check=False)
    if not os.path.exists(ses):
        raise SystemExit("Freerouting produced no session (see %s/freerouting.log)" % WORK)
    return import_ses(board, ses)


# ------------------------------------------------------------ pour + silk --
def pour(board):
    gnd = board._nets["GND"]
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer)
        z.SetNetCode(gnd.GetNetCode())
        z.SetLocalClearance(mm(R["clearance"]))
        z.SetMinThickness(mm(0.3))
        z.SetThermalReliefGap(mm(0.35))
        z.SetThermalReliefSpokeWidth(mm(0.5))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        z.SetAssignedPriority(0)
        o = z.Outline()
        o.NewOutline()
        for x, y in ((D.BX0, D.BY0), (D.BX1, D.BY0), (D.BX1, D.BY1), (D.BX0, D.BY1)):
            o.Append(mm(OX + x), mm(OY + y))
        board.Add(z)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())


def build(passes=300):
    """one routing run for every net (GND too, so no pad depends on the pour), then the GND pours"""
    b = place()
    nt, nv = route(b, passes, int(os.environ.get("VIA_COST", "50")), route_gnd=True)
    for t in list(b.GetTracks()):   # the jumpers came back in the session too
        pass
    pcbnew.SaveBoard(BOARD_FILE, b)
    b = pcbnew.LoadBoard(BOARD_FILE)
    b._nets = {n: b.FindNet(n) for n in D.nets()}
    pour(b)
    pcbnew.SaveBoard(BOARD_FILE, b)
    b = pcbnew.LoadBoard(BOARD_FILE)
    b.BuildConnectivity()
    un = b.GetConnectivity().GetUnconnectedCount(True)
    print("routed: %d segments, %d vias, %d unconnected" % (nt, nv, un))
    return un


if __name__ == "__main__":
    if sys.argv[1:] == ["place"]:
        b = place()
        pcbnew.SaveBoard(BOARD_FILE, b)
        print("placed ->", BOARD_FILE)
        sys.exit(0)
    build(int(os.environ.get("PASSES", "300")))
