"""Placement search for the lower board: python3 run.py W H yU iters seed [start.json|x] [T0] [seconds]"""
import json
import sys
from collections import Counter

import stack

W, H, yU, iters, seed = (int(a) for a in sys.argv[1:6])
start = None
if len(sys.argv) > 6 and sys.argv[6] != "x":
    start, _ = stack.load(sys.argv[6])
T0 = float(sys.argv[7]) if len(sys.argv) > 7 else 15.0
tl = float(sys.argv[8]) if len(sys.argv) > 8 else None
st = stack.Stack(W, H, yU)
out = "placement_%dx%d_u%d_s%d.json" % (W, H, yU, seed)


def save(c):
    d = dict(c)
    d["_board"] = dict(W=W, H=H, yU=yU)
    d["_frozen"] = sorted(stack.FROZEN)
    json.dump(d, open(out, "w"))


best = st.anneal(iters, seed, start=start, T0=T0, tlimit=tl)
if best is None:
    print("no valid placement")
    sys.exit(1)
score, c, conns, failed = best
save(c)
print("W%d H%d yU%d seed %d score %.1f failed %s %s" % (W, H, yU, seed, score, failed,
                                                          Counter(x["kind"] for x in conns)), flush=True)
