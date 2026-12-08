import perf, json, render2d, sys
W, H, sd = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
c = json.load(open('placement_%dx%d_s%d.json' % (W, H, sd)))
c = {k: (tuple(v) if k != 'pads' else [tuple(p) for p in v]) for k, v in c.items()}
b = perf.build(W, H, c)
conns, cost = perf.route_mix(b)
print(cost, b.problems())
render2d.draw(b, conns, sys.argv[4] if len(sys.argv) > 4 else '/tmp/r.png')
