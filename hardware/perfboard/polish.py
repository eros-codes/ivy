"""Greedy polish of a placement: move each part / pad to its best spot while that helps.
python3 polish.py in.json out.json [seconds]"""
import json
import sys
import time

import stack
from perf import ALL_PADS

src, dst = sys.argv[1], sys.argv[2]
tl = float(sys.argv[3]) if len(sys.argv) > 3 else 900
c, meta = stack.load(src)
st = stack.Stack(meta["W"], meta["H"], meta["yU"])
W, H = st.W, st.H


def save(c):
    d = dict(c)
    d["_board"] = meta
    d["_frozen"] = sorted(stack.FROZEN)
    json.dump(d, open(dst, "w"))


best = st.evaluate(c)[0]
print("start %.1f" % best, flush=True)
t0 = time.time()
improved = True
while improved and time.time() - t0 < tl:
    improved = False
    for ref in stack.ORDER:
        if ref in stack.FROZEN:
            continue
        cur = c[ref]
        for s in stack.MOVABLE[ref]:
            for x in range(W):
                for y in range(H):
                    for h in stack.hs_of(ref):
                        o = (s, x, y, h)
                        if o == cur:
                            continue
                        n = dict(c)
                        n[ref] = o
                        ev = st.evaluate(n)
                        if ev and ev[0] < best - 1e-6:
                            best, c, cur = ev[0], n, o
                            improved = True
                            print("%s -> %s : %.1f" % (ref, o, best), flush=True)
                            save(c)
    fx = stack.fixed_pads(W, H, st.yU)
    for i in range(len(ALL_PADS)):
        if i in fx:
            continue
        b = st.build({k: v for k, v in c.items() if k != "pads"})
        free = [h for h in st.pad_ok(b) if h not in c["pads"]]
        for h in free + [c["pads"][j] for j in range(len(c["pads"])) if j not in fx and j != i]:
            n = dict(c)
            pads = list(c["pads"])
            if h in pads:
                j = pads.index(h)
                pads[i], pads[j] = pads[j], pads[i]
            else:
                pads[i] = h
            n["pads"] = pads
            ev = st.evaluate(n)
            if ev and ev[0] < best - 1e-6:
                best, c = ev[0], n
                improved = True
                print("pad %d -> %s : %.1f" % (i, h, best), flush=True)
                save(c)
save(c)
print("done %.1f" % best)
