"""2D check render of both sides (side B mirrored as seen from B)."""
from PIL import Image, ImageDraw
import perf

S = 34


def draw(b, segs, path, failed=()):
    W, H = b.W, b.H
    m = 60
    img = Image.new("RGB", (2 * (W * S + 2 * m), H * S + 2 * m + 40), "white")
    d = ImageDraw.Draw(img)
    for si, side in enumerate("AB"):
        ox = si * (W * S + 2 * m) + m
        oy = m

        def P(x, y):
            if side == "B":
                x = W - 1 - x
            return ox + x * S + S // 2, oy + y * S + S // 2

        d.text((ox, 10), "side " + side + (" (mirrored, seen from B)" if side == "B" else " (ESP side)"), fill="black")
        d.rectangle([ox, oy, ox + W * S, oy + H * S], outline="#7a6", fill="#e9f3dc")
        for p in b.parts:
            if p.side != side:
                continue
            for bd in p.bodies:
                x0, y0 = P(bd["x0"], bd["y0"])
                x1, y1 = P(bd["x1"], bd["y1"])
                x0, x1 = sorted((x0, x1))
                x0 -= S // 2 if False else 0
                col = bd["color"]
                if bd["z0"] >= 6:
                    d.rectangle([x0 - S / 2, y0 - S / 2, x1 - S / 2, y1 - S / 2] if False else [x0, y0, x1, y1], outline=col)
                else:
                    d.rectangle([x0, y0, x1, y1], outline=col, width=3)
                d.text((x0 + 3, y0 + 2), p.ref, fill=col)
        for x in range(W):
            for y in range(H):
                cx, cy = P(x, y)
                d.ellipse([cx - 3, cy - 3, cx + 3, cy + 3], outline="#b98")
        for cn in segs:
            if cn["side"] != side:
                continue
            col = perf.NET_COLOR.get(cn["net"], "#000")
            pts = [P(*h) for h in cn["path"]]
            if cn["kind"] == "wire":
                (x0, y0), (x1, y1) = pts
                d.line([(x0, y0), (x1, y1)], fill=col, width=3)
            elif cn["kind"] == "fail":
                d.line(pts, fill="red", width=1)
            else:
                d.line(pts, fill="#999", width=11)
                d.line(pts, fill=col, width=6)
        for p in b.parts:
            for pn in p.pins:
                cx, cy = P(pn["x"], pn["y"])
                col = perf.NET_COLOR.get(pn["net"], "#999") if pn["net"] else "#999"
                d.ellipse([cx - 7, cy - 7, cx + 7, cy + 7], fill=col, outline="black")
                if p.kind == "pad":
                    d.rectangle([cx - 9, cy - 9, cx + 9, cy + 9], outline="black", width=2)
    d.text((10, H * S + 2 * m + 10), "failed: " + ", ".join(failed), fill="red")
    img.save(path)
