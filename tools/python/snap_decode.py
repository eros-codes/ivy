#!/usr/bin/env python3
"""Turns a SNAP from the robot's serial log into pictures (update 17).

    python tools/python/snap_decode.py serial.log            → snap_1.png (and snap_1_other.png)

In the serial monitor: SNAP (the robot must be awake), then save the log. Every SNAP in the
log becomes a PNG in the colours the robot reads, plus one with the other byte order (if that
one looks right instead, the byte order setting is wrong).
"""
import base64, sys

import numpy as np

try:
    import cv2
except ImportError:
    cv2 = None


def to_rgb(raw, w, h, little_endian):
    a = np.frombuffer(raw, np.uint8).reshape(h, w, 2).astype(np.uint16)
    v = (a[:, :, 1] << 8 | a[:, :, 0]) if little_endian else (a[:, :, 0] << 8 | a[:, :, 1])
    r = ((v >> 11) & 31) * 255 // 31
    g = ((v >> 5) & 63) * 255 // 63
    b = (v & 31) * 255 // 31
    return np.dstack([r, g, b]).astype(np.uint8)


def save(path, rgb):
    if cv2 is not None:
        cv2.imwrite(path, rgb[:, :, ::-1])
    else:  # no OpenCV: a plain PPM
        path = path[:-4] + ".ppm"
        with open(path, "wb") as f:
            f.write(b"P6 %d %d 255\n" % (rgb.shape[1], rgb.shape[0]) + rgb.tobytes())
    print("wrote", path)


def main():
    lines = open(sys.argv[1], errors="replace").read().splitlines()
    k = 0
    i = 0
    while i < len(lines):
        if lines[i].startswith("SNAP,"):
            _, w, h, order = lines[i].strip().split(",")
            w, h = int(w), int(h)
            data = []
            i += 1
            while i < len(lines) and not lines[i].startswith("SNAPEND"):
                if lines[i] and all(c.isalnum() or c in "+/=" for c in lines[i].strip()):
                    data.append(lines[i].strip())
                i += 1
            raw = base64.b64decode("".join(data))[: w * h * 2]
            if len(raw) < w * h * 2:
                print("SNAP %d is cut short (%d of %d bytes)" % (k + 1, len(raw), w * h * 2))
                continue
            k += 1
            le = order == "LE"
            save("snap_%d.png" % k, to_rgb(raw, w, h, le))
            save("snap_%d_other.png" % k, to_rgb(raw, w, h, not le))
        i += 1
    if k == 0:
        print("no SNAP in this log")


if __name__ == "__main__":
    main()
