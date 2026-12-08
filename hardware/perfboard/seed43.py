import json, perf
W, H = 12, 17
c = json.load(open('final_placement.json'))
c = {k: (tuple(v) if k != 'pads' else [tuple(p) for p in v]) for k, v in c.items()}
for ref in ("C2", "R7"):
    best = None
    hs = (True, False)
    for s in perf.MOVABLE[ref]:
        for x in range(W):
            for y in range(H):
                for h in hs:
                    n = dict(c); n[ref] = (s, x, y, h)
                    ev = perf.evaluate(W, H, n)
                    if ev and (best is None or ev[0] < best[0]):
                        best = (ev[0], n)
    print(ref, best[0] if best else None)
    c = best[1]
json.dump(c, open('seed43.json', 'w'))
