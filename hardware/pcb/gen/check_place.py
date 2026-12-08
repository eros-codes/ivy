"""Placement checks (before routing) + a quick picture of both sides.

- copper gaps between pads (different nets), pads to board edge, holes to holes
- bodies on the same side that collide (in plan and in height)
- solder joints / leads that would sit under another part's body
- everything inside the board (ESP32 and ADS1115 may overhang a little)
"""
import itertools
import math
import sys

import design as D

JOINT = 1.6      # solder joint + clipped lead height on the side opposite the part
LEAD_H = 1.0     # lead / wire height on the part's own side right at the hole


def pad_gap(a, b):
    return math.hypot(a["x"] - b["x"], a["y"] - b["y"]) - a["size"] / 2 - b["size"] / 2


def overlap(a, b, m=0.0):
    return a["x0"] < b["x1"] + m and b["x0"] < a["x1"] + m and a["y0"] < b["y1"] + m and b["y0"] < a["y1"] + m


def in_body(bd, x, y, r):
    if bd["round"]:
        cx, cy = (bd["x0"] + bd["x1"]) / 2, (bd["y0"] + bd["y1"]) / 2
        return math.hypot(x - cx, y - cy) < (bd["x1"] - bd["x0"]) / 2 + r
    return bd["x0"] - r < x < bd["x1"] + r and bd["y0"] - r < y < bd["y1"] + r


def bodies_touch(a, b):
    if not overlap(a, b):
        return False
    if a["round"] or b["round"]:
        # circle vs box/circle: test the circle's centre against the other grown by the radius
        c, o = (a, b) if a["round"] else (b, a)
        cx, cy, r = (c["x0"] + c["x1"]) / 2, (c["y0"] + c["y1"]) / 2, (c["x1"] - c["x0"]) / 2
        if o["round"]:
            ox, oy, orr = (o["x0"] + o["x1"]) / 2, (o["y0"] + o["y1"]) / 2, (o["x1"] - o["x0"]) / 2
            return math.hypot(cx - ox, cy - oy) < r + orr
        dx = max(o["x0"] - cx, 0, cx - o["x1"])
        dy = max(o["y0"] - cy, 0, cy - o["y1"])
        return math.hypot(dx, dy) < r
    return True


def check(verbose=True):
    R = D.RULES
    errs = []
    pads = [(p, pd) for p in D.PARTS for pd in p.pads]
    for (pa, a), (pb, b) in itertools.combinations(pads, 2):
        d = math.hypot(a["x"] - b["x"], a["y"] - b["y"])
        if d < 1e-6 and pa is pb:
            continue
        gap = pad_gap(a, b)
        hole = d - a["drill"] / 2 - b["drill"] / 2
        if hole < 0.5:
            errs.append("holes %s.%s / %s.%s only %.2f mm apart" % (pa.ref, a["num"], pb.ref, b["num"], hole))
        elif (a["net"] != b["net"] or a["net"] is None) and gap < R["clearance"]:
            errs.append("copper %s.%s / %s.%s gap %.2f" % (pa.ref, a["num"], pb.ref, b["num"], gap))
    for p, a in pads:
        r = a["size"] / 2
        e = min(a["x"] - r - D.BX0, D.BX1 - a["x"] - r, a["y"] - r - D.BY0, D.BY1 - a["y"] - r)
        if e < R["edge"]:
            errs.append("%s.%s %.2f mm from the edge" % (p.ref, a["num"], e))
    # bodies
    allb = [(p, bd) for p in D.PARTS for bd in p.bodies]
    for (pa, a), (pb, b) in itertools.combinations(allb, 2):
        if pa is pb or pa.side != pb.side:
            continue
        if a["h0"] >= b["h1"] or b["h0"] >= a["h1"]:
            continue
        if bodies_touch(a, b):
            errs.append("%s side: %s (%s) hits %s (%s)" % (pa.side, a["label"], pa.ref, b["label"], pb.ref))
    # joints / leads under other bodies
    for p, a in pads:
        for q, bd in allb:
            if q is p or q.ref == "U1":
                continue
            if not in_body(bd, a["x"], a["y"], a["size"] / 2 - 0.2):
                continue
            # what sticks out at this hole on q's side?
            if q.side == p.side:
                need = LEAD_H if p.kind != "wire" else 2.0
            else:
                need = JOINT
            if bd["h0"] < need:
                errs.append("%s.%s (%s) under %s of %s (%s side, %.1f mm free, needs %.1f)"
                            % (p.ref, a["num"], a["net"], bd["label"], q.ref, q.side, bd["h0"], need))
    # under the ADS1115: everything lower than ADS_FREE
    ads = [bd for bd in D.PARTS[[p.ref for p in D.PARTS].index("M1")].bodies if bd["label"] == "ADS1115"][0]
    for p, bd in allb:
        if p.side == "B" and p.ref != "M1" and bodies_touch(bd, ads) and bd["h1"] > D.ADS_FREE:
            errs.append("%s (%.1f mm) too tall to sit under the ADS1115" % (p.ref, bd["h1"]))
    # under the ESP32 on the front: max 6 mm
    for p, bd in allb:
        if p.side == "F" and p.ref not in ("U1", "X1", "X2") and bd["h1"] > 6.0:
            errs.append("%s too tall for under the ESP32" % p.ref)
    if verbose:
        for e in errs:
            print("  -", e)
        print("%d problems" % len(errs))
    return errs


def picture(path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import Circle, FancyBboxPatch, Rectangle

    nets = sorted(D.nets())
    cmap = plt.get_cmap("tab20")
    col = {n: cmap(i % 20) for i, n in enumerate(nets)}
    col["GND"] = (0.35, 0.35, 0.38, 1)
    fig, axs = plt.subplots(1, 2, figsize=(16, 11))
    for ax, side, title in ((axs[0], "F", "FRONT (ESP side)"), (axs[1], "B", "BACK seen THROUGH from the front")):
        ax.add_patch(FancyBboxPatch((D.BX0, D.BY0), D.BX1 - D.BX0, D.BY1 - D.BY0,
                                    boxstyle="round,pad=0,rounding_size=1", fc="#2f6f3e", ec="k", alpha=0.25))
        for p in D.PARTS:
            for bd in p.bodies:
                if p.side != side or p.ref == "U1":
                    continue
                fc = "#e8a33c" if bd["h0"] >= 10 else ("#3d7be0" if side == "F" else "#d24")
                if bd["round"]:
                    ax.add_patch(Circle(((bd["x0"] + bd["x1"]) / 2, (bd["y0"] + bd["y1"]) / 2),
                                        (bd["x1"] - bd["x0"]) / 2, fc=fc, ec="k", alpha=0.25))
                else:
                    ax.add_patch(Rectangle((bd["x0"], bd["y0"]), bd["x1"] - bd["x0"], bd["y1"] - bd["y0"],
                                           fc=fc, ec="k", alpha=0.18 if bd["h0"] >= 10 else 0.3, lw=0.8))
                ax.text((bd["x0"] + bd["x1"]) / 2, (bd["y0"] + bd["y1"]) / 2, bd["label"], fontsize=6,
                        ha="center", va="center", alpha=0.7)
        if side == "F":
            e = D.PARTS[[p.ref for p in D.PARTS].index("U1")].bodies[0]
            ax.add_patch(Rectangle((e["x0"], e["y0"]), e["x1"] - e["x0"], e["y1"] - e["y0"], fill=False,
                                   ec="#1e3a5f", ls="--", lw=1.5))
        for p in D.PARTS:
            for pd in p.pads:
                c = col.get(pd["net"], (1, 1, 1, 1))
                ax.add_patch(Circle((pd["x"], pd["y"]), pd["size"] / 2, fc=c, ec="k", lw=0.5))
                ax.add_patch(Circle((pd["x"], pd["y"]), pd["drill"] / 2, fc="white", ec="none"))
                if p.kind == "wire":
                    ax.text(pd["x"], pd["y"] + 1.25, "%s" % pd["name"], fontsize=5, ha="center")
                else:
                    ax.text(pd["x"], pd["y"] - 1.0, (pd["net"] or "nc")[:8], fontsize=4.5, ha="center")
        ax.set_xlim(D.BX0 - 2, D.BX1 + 2)
        ax.set_ylim(D.BY1 + 2, D.BY0 - 2)
        ax.set_aspect("equal")
        ax.set_title(title)
        ax.grid(alpha=0.2)
    fig.tight_layout()
    fig.savefig(path, dpi=110)


if __name__ == "__main__":
    e = check()
    picture(sys.argv[1] if len(sys.argv) > 1 else "/tmp/place.png")
