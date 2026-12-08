#!/usr/bin/env python3
"""
music_proto.py — نمونه‌ی Python الگوریتم تشخیص موسیقی (همان MusicDetector.cpp)

برای تنظیم آستانه‌ها روی صداهای واقعی اتاقت:
    python music_proto.py recording.wav            # تحلیل یک فایل WAV
    python music_proto.py --record 20              # ۲۰ ثانیه ضبط با میکروفون لپ‌تاپ
    python music_proto.py file.wav --no-plot       # فقط خروجی متنی

عددهای اینجا با lib/robot_core/src/config/Config.h یکی هستند؛ اگر اینجا
چیزی را عوض کردی و بهتر شد، همان را در Config.h هم عوض کن.
بعد با ابزار C++ «music_replay» همان فایل را چک کن تا مطمئن شوی پورت درست است.
"""
import argparse
import math
import sys
import wave

import numpy as np

# ---- same values as Config.h ------------------------------------------------
RATE = 16000
FRAME = 1024
HOP = 512
FPS = RATE / HOP
HISTORY = 192
MIN_HISTORY = 96
EVAL_EVERY = 16
CONT_FRAMES = 125
BELOW_PEAK_DB = 20.0
ABS_MIN_DB = -65.0
SPEECH_MOD_THR = 0.5
SPEECH_PENALTY = 0.7
W_CONT = 0.4
W_PER = 1.0
PER_FLOOR = 0.25
PER_SPAN = 0.5
MIN_BPM, MAX_BPM = 60.0, 180.0
ON_SCORE, OFF_SCORE = 0.55, 0.40
ON_HOLD_MS, OFF_HOLD_MS = 2500, 8000
BINS, BASS_BINS = 256, 10


def load_wav(path):
    with wave.open(path, "rb") as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width != 2:
        sys.exit("need 16-bit PCM WAV")
    x = np.frombuffer(raw, dtype=np.int16).astype(np.float32)
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    if rate != RATE:  # linear resampling, same as the C++ tool
        t_new = np.arange(int(len(x) * RATE / rate)) * rate / RATE
        x = np.interp(t_new, np.arange(len(x)), x)
    return x / 32768.0


def record(seconds):
    try:
        import sounddevice as sd
    except ImportError:
        sys.exit("pip install sounddevice  (or pass a WAV file instead)")
    print(f"recording {seconds} s ...")
    x = sd.rec(int(seconds * RATE), samplerate=RATE, channels=1, dtype="float32")
    sd.wait()
    return x[:, 0]


def analyse(x):
    win = np.hanning(FRAME).astype(np.float32)
    prev = None
    onset_hist, db_hist = [], []
    rows, events = [], []
    on = above = below = False
    above_since = below_since = 0
    frame_i = 0
    for start in range(0, len(x) - FRAME + 1, HOP):
        now = int((start + FRAME) / RATE * 1000)
        f = x[start:start + FRAME]
        rms = math.sqrt(float(np.mean(f * f)))
        db = 20 * math.log10(rms + 1e-9)
        lm = np.log(np.abs(np.fft.rfft(f * win))[1:BINS + 1] + 1e-3)
        if prev is None:
            onset = 0.0
        else:
            d = np.maximum(0.0, lm - prev)
            onset = float(d.mean() + d[:BASS_BINS].mean())
        prev = lm
        onset_hist = (onset_hist + [onset])[-HISTORY:]
        db_hist = (db_hist + [db])[-HISTORY:]
        frame_i += 1
        if frame_i % EVAL_EVERY or len(onset_hist) < MIN_HISTORY:
            continue

        # continuity
        recent = np.array(db_hist[-CONT_FRAMES:])
        peak = recent.max()
        thr = max(peak - BELOW_PEAK_DB, ABS_MIN_DB)
        continuity = float(np.mean(recent > thr))

        # periodicity (smoothed onset, autocorrelation 60..180 BPM)
        o = np.array(onset_hist)
        s = np.convolve(np.pad(o, 1, mode="edge"), [0.25, 0.5, 0.25], "valid") - o.mean()
        L = len(s)
        r0 = float(np.dot(s, s))
        lag_min = int(60 * FPS / MAX_BPM)
        lag_max = min(int(60 * FPS / MIN_BPM + 0.5), L // 2)
        best, best_lag, best_w = 0.0, 0, -1.0
        if r0 > 1e-9:
            for lag in range(lag_min, lag_max + 1):
                r = float(np.dot(s[:-lag], s[lag:])) / r0 * L / (L - lag)
                best = max(best, r)
                bpm = 60 * FPS / lag
                w = r * math.exp(-0.5 * (math.log2(bpm / 120.0) / 0.7) ** 2)
                if w > best_w:
                    best_w, best_lag = w, lag
        periodicity = min(max(best, 0.0), 1.0)
        bpm = 60 * FPS / best_lag if best_lag else 0.0
        per_norm = min(max((periodicity - PER_FLOOR) / PER_SPAN, 0.0), 1.0)

        # speech modulation (3..6 Hz share of the level envelope)
        env = np.array(db_hist[-62:])
        env = env - env.mean()
        spec = np.abs(np.fft.rfft(env)) ** 2
        freqs = np.arange(len(spec)) * FPS / len(env)
        band = (freqs > 0) & (freqs <= 10)
        speech = float(spec[(freqs >= 3) & (freqs <= 6)].sum() / max(spec[band].sum(), 1e-9))

        score = W_CONT * continuity + W_PER * per_norm
        if speech > SPEECH_MOD_THR:
            score *= SPEECH_PENALTY
        if peak < ABS_MIN_DB:
            score = 0.0
        score = min(max(score, 0.0), 1.0)

        if not on:
            if score > ON_SCORE:
                if not above:
                    above, above_since = True, now
                if now - above_since >= ON_HOLD_MS:
                    on, below = True, False
                    events.append((now, "MusicStarted", bpm))
            else:
                above = False
        else:
            if score < OFF_SCORE:
                if not below:
                    below, below_since = True, now
                if now - below_since >= OFF_HOLD_MS:
                    on, above = False, False
                    events.append((now, "MusicStopped", 0))
            else:
                below = False
        rows.append((now / 1000, db, continuity, periodicity, speech, score, bpm, on))
    return rows, events


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("wav", nargs="?", help="16-bit PCM WAV file")
    ap.add_argument("--record", type=float, help="record N seconds from the PC microphone")
    ap.add_argument("--no-plot", action="store_true")
    a = ap.parse_args()
    if a.record:
        x = record(a.record)
    elif a.wav:
        x = load_wav(a.wav)
    else:
        ap.error("give a WAV file or --record SECONDS")

    rows, events = analyse(x)
    print("  time  level  cont  period  speech  score   bpm  music")
    for r in rows:
        print(f"{r[0]:6.1f}s {r[1]:6.1f} {r[2]:5.2f} {r[3]:7.2f} {r[4]:7.2f} {r[5]:6.2f} {r[6]:5.0f}  {'ON' if r[7] else '-'}")
    for t, name, bpm in events:
        print(f">> {t / 1000:6.1f}s  {name}" + (f"  (bpm {bpm:.0f})" if bpm else ""))
    if not a.no_plot and rows:
        import matplotlib.pyplot as plt
        R = np.array([[r[0], r[2], r[3], r[4], r[5], float(r[7])] for r in rows])
        plt.figure(figsize=(11, 5))
        for i, lbl in enumerate(["continuity", "periodicity", "speech mod", "score", "music ON"], start=1):
            plt.plot(R[:, 0], R[:, i], label=lbl, linewidth=2.5 if lbl == "score" else 1.2)
        plt.axhline(ON_SCORE, ls="--", c="g", lw=0.8, label="on threshold")
        plt.axhline(OFF_SCORE, ls="--", c="r", lw=0.8, label="off threshold")
        plt.xlabel("time (s)")
        plt.ylim(-0.05, 1.1)
        plt.legend(loc="upper right")
        plt.title("Desk robot — music detector features")
        plt.tight_layout()
        plt.show()


if __name__ == "__main__":
    main()
