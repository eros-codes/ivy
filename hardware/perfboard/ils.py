import json, sys, time, random
import perf

W, H = 12, 17
src, dst, tl, seed = sys.argv[1], sys.argv[2], float(sys.argv[3]), int(sys.argv[4])
rng = random.Random(seed)
c = json.load(open(src))
c = {k: (tuple(v) if k != 'pads' else [tuple(p) for p in v]) for k, v in c.items()}
fx = perf.fixed_pads(W, H)


def polish(c, best):
    improved = True
    while improved:
        improved = False
        refs = list(perf.MOVABLE)
        rng.shuffle(refs)
        for ref in refs:
            hs = (0, 1, 2, 3) if ref == "Q2" else (True, False)
            x0, y0 = c[ref][1], c[ref][2]
            for s in perf.MOVABLE[ref]:
                for x in range(max(0, x0 - 4), min(W, x0 + 5)):
                    for y in range(max(0, y0 - 4), min(H, y0 + 5)):
                        for h in hs:
                            o = (s, x, y, h)
                            if o == c[ref]:
                                continue
                            n = dict(c); n[ref] = o
                            ev = perf.evaluate(W, H, n)
                            if ev and ev[0] < best - 1e-6:
                                best, c = ev[0], n
                                improved = True
        for i in range(len(c["pads"])):
            if i in fx:
                continue
            b = perf.build(W, H, {k: v for k, v in c.items() if k != "pads"})
            cands = [h for h in perf.pad_ok(b) if h not in c["pads"]] + [c["pads"][j] for j in range(len(c["pads"])) if j not in fx and j != i]
            for h in cands:
                pads = list(c["pads"])
                if h in pads:
                    j = pads.index(h); pads[i], pads[j] = pads[j], pads[i]
                else:
                    pads[i] = h
                n = dict(c); n["pads"] = pads
                ev = perf.evaluate(W, H, n)
                if ev and ev[0] < best - 1e-6:
                    best, c = ev[0], n
                    improved = True
    return c, best


best = perf.evaluate(W, H, c)[0]
c, best = polish(c, best)
print("start", best, flush=True)
json.dump(c, open(dst, "w"))
t0 = time.time()
while time.time() - t0 < tl:
    n = dict(c)
    for _ in range(rng.randint(2, 4)):
        m = perf.mutate(n, W, H, rng)
        if m:
            n = m
    ev = perf.evaluate(W, H, n)
    if not ev:
        continue
    n, sc = polish(n, ev[0])
    if sc < best - 1e-6:
        best, c = sc, n
        json.dump(c, open(dst, "w"))
        print("%.0fs %.1f" % (time.time() - t0, best), flush=True)
print("done", best)
