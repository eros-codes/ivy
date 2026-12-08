#!/usr/bin/env python3
"""Builds a camera test set for the robot's vision from REAL webcam videos.

    python tools/python/vision_testset.py --data DIR --out OUT

DIR holds the public tracking benchmark videos with a hand-labelled face box on every frame
(Wu, Lim, Yang: "Online Object Tracking: A Benchmark", CVPR 2013; copies in opencv_extra):
    DIR/dudek/dudek.webm + gt.txt      a man at his desk, talking, gesturing, a few occlusions
    DIR/david/david.webm + gt.txt      a man walking around a dim room, lighting changes
    DIR/faceocc2/faceocc2.webm + gt.txt a face often covered by a book / a hat
    DIR/vtest.avi                      people walking through a hall (OpenCV sample)
    DIR/yunet.onnx                     a face detector to stand in for the robot's (OpenCV zoo)

Each scene is turned into what the robot sees: 320x240 RGB565 → 160x120 grey at 8 fps, plus
a face detection on every 3rd frame. On top of the real footage, with known size and timing:
    bump   the desk is knocked: a short decaying shake of the camera
    buzz   the robot's own vibration motor: fast jitter + blur for ~1 s
    move   the robot is picked up / pushed: a big slow camera movement
    creep  the robot slides a little
    light  a lamp switched on/off (whole picture) with the camera's auto-exposure catching up
    half   light change on one side only (curtain, monitor)
The robot often knows when it moves itself (IMU, vibration motor): every disturbance has a
"hint" flag; the *_nohint variants hide it, for the case where nothing told the robot.

Output per scene: NAME.gray (frames of 160x120 bytes), NAME.json (per frame: time, faces
seen by the detector, ground-truth face, camera moving?, light changing?, hint).
"""
import argparse, json, math, os, random
import cv2
import numpy as np

FPS = 8.0
STEP_MS = 125
FACE_EVERY = 3          # like the firmware: face detection on every 3rd camera frame
OUT_W, OUT_H = 320, 240
CROP = 0.86             # the "camera" sees this part of the source; it can move inside it


def rgb565_gray(img_bgr):
    """What the robot does: RGB565 pixels → luma → 2x2 average to 160x120."""
    b = (img_bgr[:, :, 0].astype(np.int32) >> 3) << 3
    g = (img_bgr[:, :, 1].astype(np.int32) >> 2) << 2
    r = (img_bgr[:, :, 2].astype(np.int32) >> 3) << 3
    y = (r * 77 + g * 150 + b * 29) >> 8
    y = (y[0::2, 0::2] + y[1::2, 0::2] + y[0::2, 1::2] + y[1::2, 1::2]) >> 2
    return y.astype(np.uint8)


def read_scene(path, gt_path, crop43):
    cap = cv2.VideoCapture(path)
    frames = []
    while True:
        ok, f = cap.read()
        if not ok:
            break
        frames.append(f)
    gts = [None] * len(frames)
    if gt_path:
        lines = [l for l in open(gt_path).read().split("\n") if l.strip()]
        off = len(frames) - len(lines)  # David's labels start part-way into the video
        for i, l in enumerate(lines):
            x, y, w, h = map(float, l.replace(",", " ").split()[:4])
            gts[off + i] = (x + w / 2, y + h / 2, w)
    H, W = frames[0].shape[:2]
    x0 = 0
    if crop43 and W * 3 > H * 4:  # 3:2 → 4:3 like the OV2640
        nw = H * 4 // 3
        x0 = (W - nw) // 2
        frames = [f[:, x0:x0 + nw] for f in frames]
        gts = [None if g is None else (g[0] - x0, g[1], g[2]) for g in gts]
    return frames, gts


def resample(frames, gts, src_fps):
    step = src_fps / FPS
    idx = [int(round(i * step)) for i in range(int(len(frames) / step))]
    return [frames[i] for i in idx if i < len(frames)], [gts[i] for i in idx if i < len(frames)]


def disturbance(kind, n, rr):
    """Camera offset (dx, dy in source-pixels fraction of width), blur, gain per frame, + flags."""
    dx = np.zeros(n); dy = np.zeros(n); rot = np.zeros(n); blur = np.zeros(n)
    gain = np.ones(n); half = np.zeros(n)
    ego = np.zeros(n, bool); light = np.zeros(n, bool)
    t = 4 * int(FPS)  # leave the first 4 s alone (the robot is getting to know the room)
    while t < n - 3 * FPS:
        if kind == "bump":
            amp = rr.uniform(0.012, 0.03); ang = rr.uniform(0, 2 * math.pi)
            L = int(0.8 * FPS)
            for k in range(L):
                a = amp * math.exp(-k / (0.25 * FPS)) * math.cos(2 * math.pi * 3.1 * k / FPS + rr.uniform(-.3, .3))
                dx[t + k] += a * math.cos(ang); dy[t + k] += a * math.sin(ang)
                blur[t + k] = abs(a) * 120
                ego[t + k] = True
            t += L + int(rr.uniform(3, 6) * FPS)
        elif kind == "buzz":
            L = int(rr.uniform(0.6, 1.4) * FPS)
            for k in range(L):
                dx[t + k] += rr.gauss(0, 0.006); dy[t + k] += rr.gauss(0, 0.006)
                blur[t + k] = rr.uniform(1.5, 3.5)
                ego[t + k] = True
            t += L + int(rr.uniform(3, 6) * FPS)
        elif kind == "move":
            L = int(rr.uniform(1.5, 2.5) * FPS)
            tx, ty, tr = rr.uniform(-.06, .06), rr.uniform(-.04, .04), rr.uniform(-4, 4)  # where it ends up
            base_x, base_y, base_r = dx[t - 1], dy[t - 1], rot[t - 1]
            for k in range(L):
                u = (1 - math.cos(math.pi * (k + 1) / L)) / 2
                dx[t + k] = base_x + (tx - base_x) * u + rr.gauss(0, 0.003)
                dy[t + k] = base_y + (ty - base_y) * u + rr.gauss(0, 0.003)
                rot[t + k] = base_r + (tr - base_r) * u
                blur[t + k] = 3.0 * math.sin(math.pi * u) + 0.5
                ego[t + k] = True
            dx[t + L:] = dx[t + L - 1]; dy[t + L:] = dy[t + L - 1]; rot[t + L:] = rot[t + L - 1]
            t += L + int(rr.uniform(4, 7) * FPS)
        elif kind == "creep":
            L = int(rr.uniform(1.0, 2.0) * FPS)
            vx = (-1 if dx[t - 1] > 0 else 1) * rr.uniform(0.002, 0.004)
            for k in range(L):
                dx[t + k] = dx[t - 1] + vx * (k + 1)
                ego[t + k] = True
            dx[t + L:] = dx[t + L - 1]
            t += L + int(rr.uniform(4, 7) * FPS)
        elif kind == "light":
            f = rr.choice([0.55, 0.65, 1.5, 1.8])
            L = int(1.0 * FPS)  # auto-exposure brings it most of the way back in ~1 s
            for k in range(n - t):
                back = 1 - 0.8 * (1 - math.exp(-k / (0.35 * FPS)))
                gain[t + k] *= 1 + (f - 1) * back
                if k < L:
                    light[t + k] = True
            t += int(rr.uniform(5, 8) * FPS)
        elif kind == "half":
            L = int(rr.uniform(2, 4) * FPS)
            side = rr.choice([-1, 1]) * rr.uniform(0.35, 0.6)
            for k in range(L):
                half[t + k] = side
                light[t + k] = k < 2 or k >= L - 2
            t += L + int(rr.uniform(4, 7) * FPS)
        else:
            break
    return dx, dy, rot, blur, gain, half, ego, light


def render(frame, gt, dx, dy, rot, blur, gain, half, rr):
    H, W = frame.shape[:2]
    cw, ch = W * CROP, H * CROP
    cx = W / 2 + dx * W
    cy = H / 2 + dy * W
    M = cv2.getRotationMatrix2D((cx, cy), rot, 1.0)
    # source → output: rotate about the crop centre, then take the crop
    S = np.array([[OUT_W / cw, 0, -(cx - cw / 2) * OUT_W / cw], [0, OUT_H / ch, -(cy - ch / 2) * OUT_H / ch]])
    A = S @ np.vstack([M, [0, 0, 1]])
    out = cv2.warpAffine(frame, A, (OUT_W, OUT_H), flags=cv2.INTER_LINEAR, borderMode=cv2.BORDER_REFLECT)
    if blur > 0.6:
        k = int(blur) * 2 + 1
        out = cv2.GaussianBlur(out, (k, k), blur / 2)
    img = out.astype(np.float32)
    if half != 0:
        ramp = np.clip((np.arange(OUT_W) / OUT_W - 0.5) * 6 * np.sign(half) + 0.5, 0, 1)
        img *= 1 + abs(half) * ramp[None, :, None]
    img = img * gain + np.random.default_rng(rr.randint(0, 1 << 30)).normal(0, 1.5, img.shape)
    out = np.clip(img, 0, 255).astype(np.uint8)
    g = None
    if gt is not None:
        p = A @ np.array([gt[0], gt[1], 1.0])
        g = [float(p[0] / OUT_W * 2 - 1), float(p[1] / OUT_H * 2 - 1), float(gt[2] / cw)]
        if not (-1 <= g[0] <= 1 and -1 <= g[1] <= 1):
            g = None
    return out, g


def build(name, frames, gts, kind, hint, det, out_dir, rr):
    n = len(frames)
    dx, dy, rot, blur, gain, half, ego, light = disturbance(kind, n, rr) if kind else (
        np.zeros(n), np.zeros(n), np.zeros(n), np.zeros(n), np.ones(n), np.zeros(n), np.zeros(n, bool), np.zeros(n, bool))
    meta = dict(name=name, kind=kind or "clean", fps=FPS, frames=[])
    with open(os.path.join(out_dir, name + ".gray"), "wb") as fo:
        for i in range(n):
            img, g = render(frames[i], gts[i], dx[i], dy[i], rot[i], blur[i], gain[i], half[i], rr)
            fo.write(rgb565_gray(img).tobytes())
            faces = []
            if i % FACE_EVERY == 0:
                det.setInputSize((OUT_W, OUT_H))
                _, fs = det.detect(img)
                if fs is not None:
                    for f in fs:
                        faces.append([float((f[0] + f[2] / 2) / OUT_W * 2 - 1), float((f[1] + f[3] / 2) / OUT_H * 2 - 1),
                                      float(f[2] / OUT_W), float(f[-1])])
            meta["frames"].append(dict(t=i * STEP_MS, gt=g, faces=faces, tried=i % FACE_EVERY == 0,
                                       ego=bool(ego[i]), light=bool(light[i]), hint=bool(ego[i]) and hint))
    json.dump(meta, open(os.path.join(out_dir, name + ".json"), "w"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--seed", type=int, default=15)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    det = cv2.FaceDetectorYN.create(os.path.join(a.data, "yunet.onnx"), "", (OUT_W, OUT_H), 0.6, 0.3, 5000)
    scenes = {}
    for s in ["dudek", "david", "faceocc2"]:
        f, g = read_scene(os.path.join(a.data, s, s + ".webm"), os.path.join(a.data, s, "gt.txt"), True)
        scenes[s] = resample(f, g, 25.0)
    vf, vg = read_scene(os.path.join(a.data, "vtest.avi"), None, False)
    scenes["hall"] = resample(vf, vg, 10.0)
    # an empty room: the hall with the walkers removed (median of all frames), held for 60 s
    bg = np.median(np.stack(vf[::5]), axis=0).astype(np.uint8)
    scenes["empty"] = ([bg] * int(60 * FPS), [None] * int(60 * FPS))
    for s, (f, g) in scenes.items():
        for kind in [None, "bump", "buzz", "move", "creep", "light", "half"]:
            for hint in ([True, False] if kind in ("bump", "buzz", "move", "creep") else [True]):
                rr = random.Random(f"{a.seed}-{s}-{kind}-{hint}")
                name = f"{s}_{kind or 'clean'}" + ("" if hint else "_nohint")
                build(name, f, g, kind, hint, det, a.out, rr)
                print(name, len(f), "frames")


if __name__ == "__main__":
    main()
