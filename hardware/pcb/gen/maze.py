"""Finishes what the autorouter left: a small grid router (0.1 mm, both layers, vias).

    python3 maze.py

Reroutes the nets DRC finds in clearance trouble, then connects every net DRC calls open. Every
other net's copper is an obstacle grown by the clearance + half the new track, so what it draws
keeps the rules. When a net is walled in, the tracks in its way are taken up and routed again
(GND's tracks are simply dropped: the two GND pours join it). Ends with a fresh pour fill.
"""
import heapq
import math
import os
import re
import subprocess
import sys

import numpy as np
from scipy import ndimage
from scipy.sparse import csr_matrix
from scipy.sparse.csgraph import dijkstra

import pcbnew

import design as D
import make_pcb as M

G = 0.1                      # grid (mm)
CLR = D.RULES["clearance"] + 0.01
EDGE = D.RULES["edge"] + 0.05
VIA_D, VIA_DRILL = D.RULES["via_d"], D.RULES["via_drill"]
VIA_COST = 25.0
X0, Y0 = D.BX0, D.BY0
NX = int(math.ceil((D.BX1 - D.BX0) / G)) + 1
NY = int(math.ceil((D.BY1 - D.BY0) / G)) + 1
LAYERS = (pcbnew.F_Cu, pcbnew.B_Cu)
YY, XX = np.mgrid[0:NY, 0:NX]
PXX = X0 + XX * G
PYY = Y0 + YY * G


def mm(v):
    return pcbnew.ToMM(v)


def to_cell(x, y):
    return int(round((x - X0) / G)), int(round((y - Y0) / G))


def disk(mask, x, y, r):
    i0, i1 = max(int((x - r - X0) / G) - 1, 0), min(int((x + r - X0) / G) + 2, NX)
    j0, j1 = max(int((y - r - Y0) / G) - 1, 0), min(int((y + r - Y0) / G) + 2, NY)
    if i0 >= i1 or j0 >= j1:
        return
    sub = (PXX[j0:j1, i0:i1] - x) ** 2 + (PYY[j0:j1, i0:i1] - y) ** 2 <= r * r
    mask[j0:j1, i0:i1] |= sub


def capsule(mask, x0, y0, x1, y1, r):
    i0, i1 = max(int((min(x0, x1) - r - X0) / G) - 1, 0), min(int((max(x0, x1) + r - X0) / G) + 2, NX)
    j0, j1 = max(int((min(y0, y1) - r - Y0) / G) - 1, 0), min(int((max(y0, y1) + r - Y0) / G) + 2, NY)
    if i0 >= i1 or j0 >= j1:
        return
    px, py = PXX[j0:j1, i0:i1], PYY[j0:j1, i0:i1]
    dx, dy = x1 - x0, y1 - y0
    L2 = dx * dx + dy * dy
    t = np.clip(((px - x0) * dx + (py - y0) * dy) / L2, 0, 1) if L2 > 0 else 0
    d2 = (px - (x0 + t * dx)) ** 2 + (py - (y0 + t * dy)) ** 2
    mask[j0:j1, i0:i1] |= d2 <= r * r


def rect(mask, x, y, w, h, grow):
    i0, i1 = max(int((x - w / 2 - grow - X0) / G), 0), min(int((x + w / 2 + grow - X0) / G) + 2, NX)
    j0, j1 = max(int((y - h / 2 - grow - Y0) / G), 0), min(int((y + h / 2 + grow - Y0) / G) + 2, NY)
    if i0 >= i1 or j0 >= j1:
        return
    px, py = PXX[j0:j1, i0:i1], PYY[j0:j1, i0:i1]
    dx = np.maximum(np.abs(px - x) - w / 2, 0)
    dy = np.maximum(np.abs(py - y) - h / 2, 0)
    mask[j0:j1, i0:i1] |= dx * dx + dy * dy <= grow * grow


def zone_mask(zone, layer):
    from matplotlib.path import Path
    m = np.zeros((NY, NX), bool)
    ps = zone.GetFilledPolysList(layer)
    pts = np.c_[PXX.ravel(), PYY.ravel()]
    for k in range(ps.OutlineCount()):
        def ring(c):
            return np.array([(mm(c.CPoint(i).x) - M.OX, mm(c.CPoint(i).y) - M.OY) for i in range(c.PointCount())])
        inside = Path(ring(ps.Outline(k))).contains_points(pts)
        for h in range(ps.HoleCount(k)):
            inside &= ~Path(ring(ps.Hole(k, h))).contains_points(pts)
        m |= inside.reshape(NY, NX)
    return m


class Copper:
    """the board's copper as simple shapes, per net"""

    def __init__(self, board):
        self.items = []   # (net, layers, kind, data)
        self.holes = []   # (x, y, r)
        self.zones = {}   # net -> {layer: mask}  (own copper only: the pour gives way to new tracks)
        for z in board.Zones():
            for L in LAYERS:
                if z.IsOnLayer(L):
                    d = self.zones.setdefault(z.GetNetname(), {l: np.zeros((NY, NX), bool) for l in LAYERS})
                    d[L] |= zone_mask(z, L)
        for fp in board.GetFootprints():
            for p in fp.Pads():
                c = p.GetPosition()
                x, y = mm(c.x) - M.OX, mm(c.y) - M.OY
                sx, sy = mm(p.GetSize().x), mm(p.GetSize().y)
                if round(p.GetOrientation().AsDegrees()) % 180 == 90:
                    sx, sy = sy, sx
                shape = p.GetShape()
                net = p.GetNetname()
                if shape == pcbnew.PAD_SHAPE_CIRCLE:
                    self.items.append((net, LAYERS, "disk", (x, y, sx / 2)))
                elif shape == pcbnew.PAD_SHAPE_OVAL:
                    if sx >= sy:
                        self.items.append((net, LAYERS, "cap", (x - (sx - sy) / 2, y, x + (sx - sy) / 2, y, sy / 2)))
                    else:
                        self.items.append((net, LAYERS, "cap", (x, y - (sy - sx) / 2, x, y + (sy - sx) / 2, sx / 2)))
                else:
                    self.items.append((net, LAYERS, "rect", (x, y, sx, sy)))
                self.holes.append((x, y, mm(p.GetDrillSize().x) / 2))
        for t in board.GetTracks():
            net = t.GetNetname()
            if t.GetClass() == "PCB_VIA":
                c = t.GetPosition()
                x, y = mm(c.x) - M.OX, mm(c.y) - M.OY
                self.items.append((net, LAYERS, "disk", (x, y, mm(t.GetWidth()) / 2)))
                self.holes.append((x, y, mm(t.GetDrillValue()) / 2))
            else:
                s, e = t.GetStart(), t.GetEnd()
                self.items.append((net, (t.GetLayer(),), "cap",
                                   (mm(s.x) - M.OX, mm(s.y) - M.OY, mm(e.x) - M.OX, mm(e.y) - M.OY,
                                    mm(t.GetWidth()) / 2)))

    def draw(self, mask, it, grow):
        net, layers, kind, d = it
        if kind == "disk":
            disk(mask, d[0], d[1], d[2] + grow)
        elif kind == "cap":
            capsule(mask, d[0], d[1], d[2], d[3], d[4] + grow)
        else:
            rect(mask, d[0], d[1], d[2], d[3], grow)

    def blocked(self, net, half, tracks=True):
        """per layer: cells where a track of half-width `half` of `net` may not be"""
        out = {}
        for L in LAYERS:
            m = np.zeros((NY, NX), bool)
            for it in self.items:
                if not tracks and len(it[1]) == 1:
                    continue
                if it[0] != net and L in it[1]:
                    self.draw(m, it, CLR + half)
            # board edge
            e = int(math.ceil((EDGE + half) / G))
            m[:e, :] = m[-e:, :] = True
            m[:, :e] = m[:, -e:] = True
            out[L] = m
        return out

    def track_masks(self, net, half):
        """other nets' tracks only, per net and layer, grown like blocked()"""
        out = {}
        for it in self.items:
            if it[0] == net or len(it[1]) != 1:
                continue
            d = out.setdefault(it[0], {L: np.zeros((NY, NX), bool) for L in LAYERS})
            self.draw(d[it[1][0]], it, CLR + half)
        return out

    def via_blocked(self, net, tracks=True):
        m = np.zeros((NY, NX), bool)
        for it in self.items:
            if it[0] != net and (tracks or len(it[1]) == 2):
                self.draw(m, it, CLR + VIA_D / 2)
        for x, y, r in self.holes:   # hole to hole
            disk(m, x, y, r + VIA_DRILL / 2 + 0.55)
        e = int(math.ceil((EDGE + VIA_D / 2) / G))
        m[:e, :] = m[-e:, :] = True
        m[:, :e] = m[:, -e:] = True
        return m

    def own(self, net):
        """per layer: the net's own copper; and where its layers are joined (pads, vias)"""
        out = {L: np.zeros((NY, NX), bool) for L in LAYERS}
        for L, zm in self.zones.get(net, {}).items():
            out[L] |= zm
        joins = []
        for it in self.items:
            if it[0] != net:
                continue
            for L in it[1]:
                self.draw(out[L], it, 0.06)
            if len(it[1]) == 2:
                joins.append(to_cell(it[3][0], it[3][1]))
        return out, joins


def clusters(own, joins):
    lab = {}
    n = 0
    for L in LAYERS:
        l, k = ndimage.label(own[L], structure=np.ones((3, 3)))
        lab[L] = np.where(l > 0, l + n, 0)
        n += k
    parent = list(range(n + 1))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for i, j in joins:
        if 0 <= i < NX and 0 <= j < NY:
            a, b = lab[LAYERS[0]][j, i], lab[LAYERS[1]][j, i]
            if a and b:
                parent[find(a)] = find(b)
    for L in LAYERS:
        v = lab[L]
        nz = v > 0
        v[nz] = np.vectorize(find)(v[nz])
    return lab


def route_one(cu, net, half, soft=False):
    """a path joining the biggest piece of `net` to the nearest other piece; None when whole,
    False when there is no way. soft: other nets' tracks may be crossed at a price, and the
    path comes back with the nets it crosses: (path, {nets})"""
    own, joins = cu.own(net)
    lab = clusters(own, joins)
    ids = sorted((set(np.unique(lab[LAYERS[0]])) | set(np.unique(lab[LAYERS[1]]))) - {0})
    if len(ids) <= 1:
        return None
    sizes = {i: int((lab[LAYERS[0]] == i).sum() + (lab[LAYERS[1]] == i).sum()) for i in ids}
    src = max(sizes, key=sizes.get)
    blk = cu.blocked(net, half, tracks=not soft)
    vblk = cu.via_blocked(net, tracks=not soft)
    pen = {L: np.zeros((NY, NX)) for L in LAYERS}
    tm = {}
    if soft:
        tm = cu.track_masks(net, half)
        for n2, d in tm.items():
            for L in LAYERS:
                pen[L] += d[L] * (4.0 if n2 == "GND" else 40.0)
    N = NX * NY
    idx = np.arange(N).reshape(NY, NX)
    free = {L: ~blk[L] | (lab[L] > 0) for L in LAYERS}
    rows, cols, wts = [], [], []
    for li, L in enumerate(LAYERS):
        f = free[L]
        off = li * N
        for dj, di, c in ((0, 1, 1.0), (1, 0, 1.0), (1, 1, 1.414), (1, -1, 1.414)):
            ja, jb = max(0, -dj), NY - max(0, dj)
            ia, ib = max(0, -di), NX - max(0, di)
            A = f[ja:jb, ia:ib] & f[ja + dj:jb + dj, ia + di:ib + di]
            u = idx[ja:jb, ia:ib][A] + off
            v = idx[ja + dj:jb + dj, ia + di:ib + di][A] + off
            pu = pen[L][ja:jb, ia:ib][A]
            pv = pen[L][ja + dj:jb + dj, ia + di:ib + di][A]
            rows += [u, v]; cols += [v, u]; wts += [c + pv, c + pu]
    V = ~vblk & free[LAYERS[0]] & free[LAYERS[1]]
    u = idx[V]
    vp = (pen[LAYERS[0]] + pen[LAYERS[1]])[V] * 2
    rows += [u, u + N]; cols += [u + N, u]; wts += [VIA_COST + vp] * 2
    gr = csr_matrix((np.concatenate(wts), (np.concatenate(rows), np.concatenate(cols))), shape=(2 * N, 2 * N))
    labs = np.concatenate([lab[LAYERS[0]].ravel(), lab[LAYERS[1]].ravel()])
    srcs = np.nonzero(labs == src)[0]
    dist, pred, _ = dijkstra(gr, directed=True, indices=srcs, return_predecessors=True, min_only=True)
    goals = np.nonzero((labs != 0) & (labs != src) & np.isfinite(dist))[0]
    if goals.size == 0:
        return False
    g = goals[np.argmin(dist[goals])]
    path = []
    while g >= 0:
        li, r = divmod(int(g), N)
        j, i = divmod(r, NX)
        path.append((li, j, i))
        g = pred[g]
    path.reverse()
    if soft:
        hit = {n2 for n2, d in tm.items() if any(d[LAYERS[li]][j, i] for li, j, i in path)}
        # a via also needs room on both layers
        for a in range(len(path) - 1):
            if path[a][0] != path[a + 1][0]:
                x, y = X0 + path[a][2] * G, Y0 + path[a][1] * G
                for it in cu.items:
                    if it[0] != net and len(it[1]) == 1:
                        x0, y0, x1, y1, r = it[3]
                        dx, dy = x1 - x0, y1 - y0
                        L2 = dx * dx + dy * dy
                        t = min(max(((x - x0) * dx + (y - y0) * dy) / L2, 0), 1) if L2 else 0
                        if math.hypot(x - x0 - t * dx, y - y0 - t * dy) < r + CLR + VIA_D / 2:
                            hit.add(it[0])
        return path, hit
    return path


def add_path(board, net, path, width):
    ni = board.FindNet(net)
    added = 0

    def P(i, j):
        return pcbnew.VECTOR2I(pcbnew.FromMM(float(M.OX + X0 + int(i) * G)), pcbnew.FromMM(float(M.OY + Y0 + int(j) * G)))
    # split into runs per layer, simplify collinear steps
    k = 0
    while k < len(path) - 1:
        li = path[k][0]
        run = [path[k]]
        while k + 1 < len(path) and path[k + 1][0] == li:
            k += 1
            run.append(path[k])
        pts = [run[0]]
        for a in range(1, len(run) - 1):
            d1 = (run[a][1] - run[a - 1][1], run[a][2] - run[a - 1][2])
            d2 = (run[a + 1][1] - run[a][1], run[a + 1][2] - run[a][2])
            if d1 != d2:
                pts.append(run[a])
        pts.append(run[-1])
        for a in range(len(pts) - 1):
            if pts[a][1:] == pts[a + 1][1:]:
                continue
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(P(pts[a][2], pts[a][1]))
            t.SetEnd(P(pts[a + 1][2], pts[a + 1][1]))
            t.SetWidth(pcbnew.FromMM(width))
            t.SetLayer(LAYERS[li])
            t.SetNet(ni)
            board.Add(t)
            added += 1
        if k + 1 < len(path) and path[k + 1][0] != li:  # a via here
            _, j, i = path[k]
            v = pcbnew.PCB_VIA(board)
            v.SetPosition(P(i, j))
            v.SetDrill(pcbnew.FromMM(VIA_DRILL))
            v.SetWidth(pcbnew.FromMM(VIA_D))
            v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
            v.SetNet(ni)
            board.Add(v)
            added += 1
            k += 1
        else:
            k += 1
    return added


def clearance_nets():
    subprocess.run([sys.executable, "drc.py"], check=True, stdout=subprocess.DEVNULL)
    t = open(os.path.join(M.WORK, "drc.txt")).read()
    bad = []
    for blk in re.findall(r"^\[(?:clearance|shorting_items|hole_clearance)\].*?(?=^\[|\Z)", t, re.M | re.S):
        nets = re.findall(r"\[([A-Za-z0-9_+]+)\]", blk.split("\n", 1)[1] if "\n" in blk else blk)
        bad.append(nets)
    return bad


def rip_up(nets):
    text = open(M.BOARD_FILE).read()
    codes = {c for c, n in re.findall(r'^  \(net (\d+) "([^"]+)"\)', text, re.M) if n in nets}
    keep = [ln for ln in text.split("\n")
            if not (re.match(r"^  \((segment|via|arc) ", ln)
                    and re.search(r"\(net (\d+)\)", ln).group(1) in codes)]
    open(M.BOARD_FILE, "w").write("\n".join(keep))


def open_nets():
    t = open(os.path.join(M.WORK, "drc.txt")).read()
    out = set()
    for blk in re.findall(r"^\[unconnected_items\].*?(?=^\[|\Z)", t, re.M | re.S):
        out |= set(re.findall(r"\[([A-Za-z0-9_+]+)\]", blk.split("\n", 1)[1]))
    return out


def main(first=()):
    trouble = clearance_nets()
    todo = open_nets()
    # nets in clearance trouble: the thinner one of each pair is taken up and routed again here
    redo = set()
    for nets in trouble:
        nets = [n for n in nets if n in D.nets()]
        if len(nets) >= 2:
            thin = min(nets[:2], key=lambda n: D.WIDTH.get(n, D.RULES["track"]))
            redo.add(thin)
    rip_up(redo)   # in the file itself: Remove() on a loaded board upsets the SWIG wrappers
    b = pcbnew.LoadBoard(M.BOARD_FILE)
    print("rerouting (clearance):", sorted(redo) or "none")
    todo |= redo
    print("to route:", sorted(todo))
    order = sorted(todo, key=lambda n: (n not in first, n == "GND", D.WIDTH.get(n, D.RULES["track"])))
    left = []
    for _ in range(3):
        progress = False
        left = []
        for net in order:
            w = D.WIDTH.get(net, D.RULES["track"])
            for k in range(60):
                cu = Copper(b)
                path = route_one(cu, net, w / 2)
                if path is None:
                    break
                if k == 59:
                    left.append(net)
                    break
                if path is False:
                    left.append(net)
                    break
                n = add_path(b, net, path, w)
                print("  %s: +%d items" % (net, n), flush=True)
                progress = True
        if not left or not progress:
            break
    print("could not connect:", left or "nothing")
    rip = set()
    for net in left:
        r = route_one(Copper(b), net, D.WIDTH.get(net, D.RULES["track"]) / 2, soft=True)
        if r and r is not True:
            print("  %s is walled in by %s" % (net, sorted(r[1])))
            rip |= r[1]
    with open(os.path.join(M.WORK, "rip.txt"), "w") as f:
        f.write(" ".join(sorted(left)) + "\n" + " ".join(sorted(rip)) + "\n")
    pcbnew.SaveBoard(M.BOARD_FILE, b)
    # the GND pour follows the new copper (a fresh process: SWIG objects don't survive a reload)
    subprocess.run([sys.executable, "-c", REFILL], check=True)


REFILL = """
import pcbnew, make_pcb as M
b = pcbnew.LoadBoard(M.BOARD_FILE)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(M.BOARD_FILE, b)
"""


def loop(rounds=10):
    """route; when a net is walled in, take up the tracks in its way and go again"""
    first = ()
    for k in range(rounds):
        subprocess.run([sys.executable, __file__, "once"] + list(first), check=True)
        left, rip = [ln.split() for ln in open(os.path.join(M.WORK, "rip.txt")).read().split("\n")[:2]]
        if not left:
            print("all connected after %d round(s)" % (k + 1))
            return True
        if not rip:
            print("stuck:", left)
            return False
        rip_up(set(rip))
        first = left
    return False


if __name__ == "__main__":
    if sys.argv[1:2] == ["once"]:
        main(tuple(sys.argv[2:]))
    else:
        loop()
