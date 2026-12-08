#!/usr/bin/env python3
"""Scores the robot's vision on a test set made by vision_testset.py.

    python tools/python/vision_eval.py build/vision_eval SET [-v]

Per scene and per group (kind of disturbance):
  on target   frames (with a labelled face) where the robot's "person is here" lies within
              0.25 (x) / 0.35 (y) of the real face, image coordinates -1..1
  in shake    the same, only while the camera moves and for 1 s after
  lost        frames with a labelled face but no idea where the person is
  jumps       the target jumps > 0.4 in one frame while the real face moved < 0.1
  false       empty room: events saying someone is there or moved (should be 0)
  startles    "big movement" events (the robot looks surprised) while the camera itself moves
"""
import glob, json, os, random, subprocess, sys
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor


# A weaker face detector than the stand-in (the robot's own is smaller): FACE_KEEP=0.4 keeps
# 40 % of the detections, FACE_MIN=0.12 drops faces narrower than 12 % of the picture,
# FACE_KEEP=0 = no face detector at all (motion only).
# VISION_IMU=1: like the robot with its motion sensor — the picture alone never says "the
# camera moved" (the *_nohint scenes then show what happens when the IMU misses a movement).
FACE_KEEP = float(os.environ.get("FACE_KEEP", "1"))
FACE_MIN = float(os.environ.get("FACE_MIN", "0"))


def txt_for(js):
    tag = f"_k{FACE_KEEP:g}_m{FACE_MIN:g}"
    txt = js[:-5] + tag + ".txt"
    if not os.path.exists(txt) or os.path.getmtime(txt) < os.path.getmtime(js):
        m = json.load(open(js))
        rr = random.Random(m["name"])
        with open(txt, "w") as f:
            for fr in m["frames"]:
                kept = [x for x in fr["faces"] if x[2] >= FACE_MIN and rr.random() < FACE_KEEP]
                fr["faces"] = kept
                faces = " ".join(f"{a:.4f} {b:.4f} {c:.4f} {d:.3f}" for a, b, c, d in fr["faces"])
                f.write(f"{fr['t']} {int(fr['hint'])} {int(fr['tried'])} {len(fr['faces'])} {faces}\n")
    return txt


def run(binary, js):
    out = subprocess.run([binary, js[:-5] + ".gray", txt_for(js)], capture_output=True, text=True).stdout
    F, E = [], []
    for line in out.splitlines():
        p = line.split()
        if p[0] == "F":
            F.append((int(p[1]) - 1000, int(p[2]), float(p[3]), float(p[4]), int(p[5])))
        elif p[0] == "E":
            E.append((int(p[1]) - 1000, p[2], float(p[3])))
    return F, E


def score(m, F, E):
    fr = m["frames"]
    s = dict(n=0, on=0, sn=0, son=0, lost=0, jumps=0, false=0, startle=0, has=0, frames=len(fr))
    egoUntil = -1
    firstGt = next((i for i, f in enumerate(fr) if f["gt"]), None)
    prev = None
    for i, f in enumerate(fr):
        if i >= len(F):
            break
        t, has, x, y, src = F[i]
        if f["ego"]:
            egoUntil = t + 1000
        s["has"] += has
        g = f["gt"]
        if g and firstGt is not None and i >= firstGt + 16:  # 2 s to find the person
            s["n"] += 1
            ok = has and abs(x - g[0]) < 0.25 and abs(y - g[1]) < 0.35
            s["on"] += ok
            s["lost"] += not has
            if t <= egoUntil:
                s["sn"] += 1
                s["son"] += ok
            if prev and prev[0] and has and prev[3] is not None:
                if abs(x - prev[1]) > 0.4 and abs(g[0] - prev[3]) < 0.1:
                    s["jumps"] += 1
        prev = (has, x, y, g[0] if g else None)
    for t, name, inten in E:
        if m["name"].startswith("empty") and name in ("PersonAppeared", "PersonMoved", "FaceSeen"):
            s["false"] += 1
    s["bigs"] = [t for t, name, inten in E if name == "PersonMoved" and inten > 0.5]
    return s


def in_windows(times, ego_t):
    return sum(1 for t in times if any(0 <= t - et <= 1000 for et in ego_t))


def main():
    binary, d = sys.argv[1], sys.argv[2]
    verbose = "-v" in sys.argv
    files = sorted(glob.glob(os.path.join(d, "*.json")))
    with ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda js: (json.load(open(js)), run(binary, js)), files))
    G = defaultdict(lambda: defaultdict(int))
    scored = [(m, score(m, F, E)) for m, (F, E) in res]
    clean = {m["name"].split("_", 1)[0]: s for m, s in scored if m["name"].endswith("_clean")}
    for m, s in scored:
        # "big movement" events while the camera moves, beyond what the same moments had
        # without the disturbance (people near the camera do make big movements)
        ego_t = [f["t"] for f in m["frames"] if f["ego"]]
        base = clean.get(m["name"].split("_", 1)[0])
        s["startle"] = max(0, in_windows(s["bigs"], ego_t) - (in_windows(base["bigs"], ego_t) if base else 0))
    for m, s in scored:
        del s["bigs"]
        scene, kind = m["name"].split("_", 1)
        grp = "people" if scene in ("dudek", "david", "faceocc2") else scene
        for k, v in s.items():
            G[(grp, kind)][k] += v
            G[(grp, "ALL")][k] += v
        if verbose:
            print(f"  {m['name']:28s} on {s['on']}/{s['n']}  shake {s['son']}/{s['sn']}  lost {s['lost']}  jumps {s['jumps']}"
                  f"  false {s['false']}  startles {s['startle']}")
    print(f"{'group':26s} {'on target':>10s} {'in shake':>9s} {'lost':>5s} {'jumps':>6s} {'false':>6s} {'startles':>8s} {'seen':>5s}")
    for (grp, kind) in sorted(G):
        s = G[(grp, kind)]
        on = f"{100 * s['on'] / s['n']:.0f}%" if s["n"] else "-"
        sh = f"{100 * s['son'] / s['sn']:.0f}%" if s["sn"] else "-"
        seen = f"{100 * s['has'] / s['frames']:.0f}%" if s["frames"] else "-"
        print(f"{grp + ' ' + kind:26s} {on:>10s} {sh:>9s} {s['lost']:5d} {s['jumps']:6d} {s['false']:6d} {s['startle']:8d} {seen:>5s}")


if __name__ == "__main__":
    main()
