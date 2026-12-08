#!/usr/bin/env python3
"""
serial_plot.py — نمودار زنده‌ی سنسورهای ربات برای کالیبراسیون آستانه‌ها

    python serial_plot.py --port COM5            # ویندوز
    python serial_plot.py --port /dev/ttyACM0    # لینوکس
    python serial_plot.py --port COM5 --log cal.csv   # ذخیره‌ی داده‌ها

اسکریپت خودش «CAL=1» را می‌فرستد. firmware این خطوط را می‌فرستد:
    IMU,ax,ay,az,lin   TOUCH,rawHead,rawBack,head,back   LIGHT,level   BAT,volts
    MIC,level,room,above,bed,steady,dips,notes,inTune,notesPerS,change,beat,regular,subdiv,bands,bpm,glide,talk,near,mode,evidence,on,song,drive,section,hype,busy
    MOTION,changed,shiftX,shiftY,cameraMoved,ignored,light,blobs,personX,personY,source
    (آپدیت ۱۲: سطر MIC عوض شده است؛ آپدیت ۱۴: ۴ ستون آخر MIC؛ آپدیت ۱۵: سطر MOTION عوض شده است)
"""
import argparse
import collections
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("pip install pyserial matplotlib")
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

N = 600


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--log")
    a = ap.parse_args()

    ser = serial.Serial(a.port, a.baud, timeout=0.05)
    time.sleep(0.5)
    ser.write(b"CAL=1\n")
    log = open(a.log, "w") if a.log else None
    data = {k: collections.deque(maxlen=N) for k in ("lin", "th", "tb", "light", "bat", "mic", "notes", "beat", "score", "motion")}

    fig, ax = plt.subplots(5, 1, figsize=(10, 9), sharex=False)
    titles = ["IMU |linear accel| (g) — hit ≈ 1.2..3+, gentle shake 0.2..0.8",
              "touch raw (head / back) — touched when > baseline × 1.08",
              "light level (LDR) — dark < 0.15, bright > 0.25",
              "microphone: level dB, notes (steady share), beat regularity, evidence/2",
              "camera: changed ratio — motion ≥ 0.012, big ≥ 0.08"]
    lines = [ax[0].plot([], [])[0], ax[1].plot([], [], label="head")[0], ax[1].plot([], [], label="back")[0],
             ax[2].plot([], [])[0], ax[3].plot([], [], label="dB/100+1")[0], ax[3].plot([], [], label="notes")[0],
             ax[3].plot([], [], label="beat")[0], ax[3].plot([], [], label="evidence/2 (1 = music)")[0],
             ax[4].plot([], [])[0]]
    for i, t in enumerate(titles):
        ax[i].set_title(t, fontsize=9)
    ax[1].legend(fontsize=7)
    ax[3].legend(fontsize=7)
    fig.tight_layout()

    def update(_):
        while ser.in_waiting:
            line = ser.readline().decode(errors="ignore").strip()
            if not line:
                continue
            if log:
                log.write(f"{time.time():.3f},{line}\n")
            p = line.split(",")
            try:
                if p[0] == "IMU":
                    data["lin"].append(float(p[4]))
                elif p[0] == "TOUCH":
                    data["th"].append(float(p[1]))
                    data["tb"].append(float(p[2]))
                elif p[0] == "LIGHT":
                    data["light"].append(float(p[1]))
                elif p[0] == "BAT":
                    data["bat"].append(float(p[1]))
                elif p[0] == "MIC":
                    data["mic"].append(float(p[1]) / 100 + 1)
                    data["notes"].append(float(p[7]))
                    data["beat"].append(float(p[12]))
                    data["score"].append(1.0 if p[21] == "1" else float(p[20]) / 2)
                elif p[0] == "MOTION":
                    data["motion"].append(float(p[1]))
                else:
                    print(line)
            except (ValueError, IndexError):
                print(line)
        series = [data["lin"], data["th"], data["tb"], data["light"], data["mic"], data["notes"], data["beat"],
                  data["score"], data["motion"]]
        for ln, d in zip(lines, series):
            ln.set_data(range(len(d)), list(d))
        for x in ax:
            x.relim()
            x.autoscale_view()
        if data["bat"]:
            fig.suptitle(f"battery {data['bat'][-1]:.2f} V", fontsize=10)
        return lines

    anim = FuncAnimation(fig, update, interval=100, cache_frame_data=False)  # noqa: F841
    try:
        plt.show()
    finally:
        ser.write(b"CAL=0\n")
        ser.close()
        if log:
            log.close()


if __name__ == "__main__":
    main()
