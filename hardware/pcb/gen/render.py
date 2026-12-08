"""Board pictures from the real fab layers (what the factory will make), no 3D needed.

    python3 render.py OUTDIR
writes board-front.png, board-back.png (the back seen from behind), copper.png
"""
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

import make_pcb as M

PX = 40           # pixels per mm
MASK_GREEN = (22, 92, 52)
TRACK_GREEN = (40, 128, 70)
PAD = (205, 175, 95)       # HASL-ish gold
SILK = (245, 245, 240)
HOLE = (25, 25, 25)
BG = (255, 255, 255)


def layer_png(layers, tmp, name, mirror=False):
    svg = os.path.join(tmp, name + ".svg")
    png = os.path.join(tmp, name + ".png")
    cmd = ["kicad-cli", "pcb", "export", "svg", "--exclude-drawing-sheet", "--page-size-mode", "2",
           "--black-and-white", "-l", ",".join(layers + ["Edge.Cuts"]), "-o", svg, M.BOARD_FILE]
    if mirror:
        cmd.insert(4, "--mirror")
    subprocess.run(cmd, check=True, capture_output=True)
    return svg, png


def raster(svg, png, w):
    subprocess.run(["rsvg-convert", "-w", str(w), "-b", "white", svg, "-o", png], check=True)
    a = np.asarray(Image.open(png).convert("L"), dtype=np.float32) / 255.0
    return 1.0 - a   # 1 = drawn


def side(tmp, s, width_px):
    mirror = s == "B"
    cu = "F.Cu" if s == "F" else "B.Cu"
    mk = "F.Mask" if s == "F" else "B.Mask"
    sk = "F.SilkS" if s == "F" else "B.SilkS"
    out = {}
    for key, lays in (("edge", []), ("cu", [cu]), ("mask", [mk]), ("silk", [sk])):
        svg, png = layer_png(lays, tmp, s + key, mirror)
        out[key] = raster(svg, png, width_px)
    return out


def holes_mask(shape, mirror):
    import pcbnew
    b = pcbnew.LoadBoard(M.BOARD_FILE)
    h, w = shape
    bb = b.GetBoardEdgesBoundingBox()
    x0, y0 = pcbnew.ToMM(bb.GetX()), pcbnew.ToMM(bb.GetY())
    bw, bh = pcbnew.ToMM(bb.GetWidth()), pcbnew.ToMM(bb.GetHeight())
    sx, sy = w / bw, h / bh
    yy, xx = np.mgrid[0:h, 0:w]
    m = np.zeros(shape, bool)
    items = []
    for fp in b.GetFootprints():
        for p in fp.Pads():
            c = p.GetPosition()
            items.append((pcbnew.ToMM(c.x), pcbnew.ToMM(c.y), pcbnew.ToMM(p.GetDrillSize().x) / 2))
    for t in b.GetTracks():
        if t.GetClass() == "PCB_VIA":
            c = t.GetPosition()
            items.append((pcbnew.ToMM(c.x), pcbnew.ToMM(c.y), pcbnew.ToMM(t.GetDrillValue()) / 2))
    for x, y, r in items:
        px = (x - x0) * sx
        if mirror:
            px = w - px
        py = (y - y0) * sy
        rr = r * sx
        x_a, x_b = int(max(px - rr - 2, 0)), int(min(px + rr + 2, w))
        y_a, y_b = int(max(py - rr - 2, 0)), int(min(py + rr + 2, h))
        sub = (xx[y_a:y_b, x_a:x_b] - px) ** 2 + (yy[y_a:y_b, x_a:x_b] - py) ** 2 <= rr * rr
        m[y_a:y_b, x_a:x_b] |= sub
    return m


def compose(L, mirror):
    edge = L["edge"]
    h, w = edge.shape
    # board area = inside the outline: flood from the borders
    from scipy import ndimage
    outside = ndimage.binary_fill_holes(edge > 0.3)
    board = outside
    img = np.zeros((h, w, 3), np.float32)
    img[:] = BG
    img[board] = MASK_GREEN
    cu = L["cu"] > 0.5
    img[board & cu] = TRACK_GREEN
    opening = (L["mask"] > 0.5) & board
    img[opening] = PAD
    silk = (L["silk"] > 0.5) & board & ~opening
    img[silk] = SILK
    img[holes_mask((h, w), mirror)] = HOLE
    img[edge > 0.5] = (60, 60, 60)
    return Image.fromarray(img.astype(np.uint8))


def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    import pcbnew
    b = pcbnew.LoadBoard(M.BOARD_FILE)
    bw = pcbnew.ToMM(b.GetBoardEdgesBoundingBox().GetWidth())
    width_px = int(bw * PX)
    with tempfile.TemporaryDirectory() as tmp:
        for s, name in (("F", "board-front.png"), ("B", "board-back.png")):
            L = side(tmp, s, width_px)
            compose(L, s == "B").save(os.path.join(outdir, name))
        # copper, both layers, seen from the front
        svg = os.path.join(tmp, "cu.svg")
        subprocess.run(["kicad-cli", "pcb", "export", "svg", "--exclude-drawing-sheet", "--page-size-mode", "2",
                        "-l", "B.Cu,F.Cu,Edge.Cuts", "-o", svg, M.BOARD_FILE], check=True, capture_output=True)
        subprocess.run(["rsvg-convert", "-w", str(width_px), "-b", "white", svg, "-o",
                        os.path.join(outdir, "copper.png")], check=True)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "/tmp/render")
