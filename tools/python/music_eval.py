#!/usr/bin/env python3
"""Scores the music detector on a labelled test set.

  python tools/python/music_eval.py build/music_eval /path/to/set     (set = WAVs + meta.json)

meta.json: [{"name": ..., "kind": "pos"|"neg"|"dontcare", "start": s, "end": s}, ...]
  pos  → must start within the music (latency is reported) and stay on until it ends
  neg  → must never start
"""
import json, os, subprocess, sys
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor


def run(binary, files):
    out = subprocess.run([binary] + files, capture_output=True, text=True).stdout
    ev = defaultdict(list)
    for line in out.splitlines():
        p = line.split()
        if len(p) >= 3 and p[1] in ("MusicStarted", "MusicStopped", "END"):
            ev[os.path.basename(p[0])[:-4]].append((p[1], float(p[2])))
    return ev


def main():
    binary, d = sys.argv[1], sys.argv[2]
    verbose = "-v" in sys.argv
    meta = json.load(open(os.path.join(d, "meta.json")))
    files = [os.path.join(d, m["name"] + ".wav") for m in meta]
    chunks = [files[i::4] for i in range(4)]
    ev = {}
    with ThreadPoolExecutor(4) as ex:
        for r in ex.map(lambda c: run(binary, c), chunks):
            ev.update(r)

    groups = defaultdict(lambda: dict(n=0, ok=0, lat=[], drop=0, early=0, stoplat=[], fails=[]))
    for m in meta:
        name, kind = m["name"], m["kind"]
        e = ev.get(name, [])
        starts = [t for k, t in e if k == "MusicStarted"]
        stops = [t for k, t in e if k == "MusicStopped"]
        grp = kind + ":" + ("_".join(name.split("_")[:3]) if kind != "neg" else "_".join(name.split("_")[:2]))
        g = groups[grp]
        g["n"] += 1
        if kind == "neg":
            if not starts:
                g["ok"] += 1
            else:
                on = 0.0
                for s in starts:
                    after = [t for t in stops if t > s]
                    on += (after[0] if after else e[-1][1]) - s
                g["fails"].append(f"{name} at {starts[0]:.1f}s ({on:.0f}s on) {m.get('note', '')}")
            continue
        s0, s1 = m["start"], m["end"]
        early = [t for t in starts if t < s0 - 0.01]
        inside = [t for t in starts if s0 <= t <= s1]
        if early:
            g["early"] += 1
        if inside:
            g["ok"] += 1
            g["lat"].append(inside[0] - s0)
            dropped = [t for t in stops if inside[0] < t < s1 - 0.5]
            if dropped:
                g["drop"] += 1
            after = [t for t in stops if t >= s1 - 0.5]
            if after:
                g["stoplat"].append(after[0] - s1)
        else:
            g["fails"].append(name)

    tot = defaultdict(lambda: [0, 0])
    print(f"{'group':34s} {'n':>4s} {'ok':>4s}  {'lat med/max':>12s} {'drops':>5s} {'early':>5s} {'stop med':>8s}")
    for k in sorted(groups):
        g = groups[k]
        lat = sorted(g["lat"])
        ls = f"{lat[len(lat)//2]:5.1f}/{lat[-1]:4.1f}" if lat else "   -"
        sl = sorted(g["stoplat"])
        ss = f"{sl[len(sl)//2]:5.1f}" if sl else "   -"
        print(f"{k:34s} {g['n']:4d} {g['ok']:4d}  {ls:>12s} {g['drop']:5d} {g['early']:5d} {ss:>8s}")
        kind = k.split(":")[0]
        tot[kind][0] += g["n"]
        tot[kind][1] += g["ok"]
        if verbose or kind == "neg":
            for f in g["fails"]:
                print("      ✗", f)
    print()
    for kind, (n, ok) in sorted(tot.items()):
        label = {"pos": "music detected", "neg": "non-music ignored", "dontcare": "far music detected"}[kind]
        print(f"{label:22s} {ok}/{n}")


if __name__ == "__main__":
    main()
