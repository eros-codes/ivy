#!/usr/bin/env python3
"""music_testset.py — مجموعه‌ی تست تشخیص آهنگ (آپدیت ۱۲)

صدای واقعی (آهنگ، حرف زدن، ۵۰ نوع صدای محیطی) را در اتاق شبیه‌سازی می‌کند و همان چیزی را
می‌سازد که میکروفون INMP441 ربات می‌شنود (16kHz، dBFS ≈ dB SPL − 102)، با برچسب:
  pos      = آهنگِ کنار ربات (باید برقصد)        neg = هیچ‌وقت (حرف، ویدیو، دیوار، غرفه، صداها)
  dontcare = آهنگ خالص در ۲٫۵ متری

    pip install numpy scipy soundfile pyroomacoustics      (و ffmpeg)
    python tools/python/music_testset.py --fetch data      # یک بار: دانلود داده‌ها از GitHub (~۱٫۵GB)
    python tools/python/music_testset.py --data data --out set_dev  --split dev
    python tools/python/music_testset.py --data data --out set_test --split test --seed 7
    python tools/python/music_eval.py build/music_eval set_dev
    python tools/python/music_eval.py build/music_eval set_test

dev: آهنگ‌های librosa + pyAudioAnalysis و ESC-50 fold 1..3 — برای طراحی.
test: آهنگ‌های Essentia و ESC-50 fold 4..5 — هیچ‌وقت برای تنظیم نگاه نشده‌اند.
آهنگ‌های خودت: فایل‌ها را با اسم m_*.wav (dev) یا t_*.wav (test) در data/src16 بگذار.
ESC-50 مجوز غیرتجاری دارد (CC BY-NC): فقط برای تست، داخل ربات نمی‌رود.
"""
import argparse, glob, json, os, random, subprocess, sys, zlib
import numpy as np
import soundfile as sf
import pyroomacoustics as pra
from scipy.signal import fftconvolve, butter, sosfilt

FS = 16000
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--fetch", metavar="DIR", help="download and convert the source data into DIR, then exit")
ap.add_argument("--data", default="data")
ap.add_argument("--out", default="set_dev")
ap.add_argument("--split", choices=["dev", "test"], default="dev")
ap.add_argument("--seed", type=int, default=1)
A = ap.parse_args()


def conv(src, dst):
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-i", src, "-ac", "1", "-ar", "16000",
                    "-sample_fmt", "s16", dst], check=True)


def fetch(d):
    os.makedirs(d, exist_ok=True)
    def clone(url, name, sparse=None):
        if os.path.isdir(os.path.join(d, name)): return
        cmd = ["git", "clone", "--depth", "1", "-q"] + (["--filter=blob:none", "--sparse"] if sparse else []) + [url, name]
        subprocess.run(cmd, cwd=d, check=True)
        if sparse:
            subprocess.run(["git", "sparse-checkout", "set", "--no-cone"] + sparse, cwd=os.path.join(d, name), check=True)
    clone("https://github.com/librosa/data", "librosa_data")
    clone("https://github.com/karolpiczak/ESC-50", "esc50")
    clone("https://github.com/tyiannak/pyAudioAnalysis", "pyaa", ["pyAudioAnalysis/data"])
    clone("https://github.com/MTG/essentia-audio", "essentia_audio",
          ["/recorded/223582*", "/recorded/Vivaldi*", "/recorded/flamenco.mp3", "/recorded/guitar_triads.flac",
           "/recorded/mozart*", "/recorded/musicbox.wav", "/recorded/dubstep.wav", "/recorded/hiphop.mp3",
           "/recorded/techno_loop.wav"])
    s16 = os.path.join(d, "src16"); os.makedirs(s16, exist_ok=True)
    L = os.path.join(d, "librosa_data/audio"); P = os.path.join(d, "pyaa/pyAudioAnalysis/data")
    E = os.path.join(d, "essentia_audio/recorded")
    files = {
        "m_waltz": L + "/147793__setuniman__sweet-waltz-0i-22mi.hq.ogg",
        "m_ragtime": L + "/442789__lena-orsa__happy-music-pistachio-ice-cream-ragtime.hq.ogg",
        "m_hungarian": L + "/Hungarian_Dance_number_5_-_Allegro_in_F_sharp_minor_(string_orchestra).hq.ogg",
        "m_fishin": L + "/Karissa_Hobbs_-_Let's_Go_Fishin'.hq.ogg",
        "m_sugarplum": L + "/Kevin_MacLeod_-_P_I_Tchaikovsky_Dance_of_the_Sugar_Plum_Fairy.hq.ogg",
        "m_vibeace": L + "/Kevin_MacLeod_-_Vibe_Ace.hq.ogg", "m_choice": L + "/admiralbob77_-_Choice_-_Drum-bass.hq.ogg",
        "m_drese": L + "/drese-midi.hq.ogg", "m_trumpet": L + "/sorohanro_-_solo-trumpet-06.hq.ogg",
        "m_scottish": P + "/scottish.wav", "m_beat170": P + "/beat/170 BPM - Simple Straight Beat - Drum Track.mp3",
        "m_salsa": P + "/beat/100 BPM - Rhythm patterns - Salsa.mp3", "m_techno": P + "/beat/120 BPM Techno Drum Loop.mp3",
        "m_psytrance": P + "/beat/200 BPM (goa psy trance).mp3",
        "s_libri1": L + "/198-209-0000.hq.ogg", "s_libri2": L + "/3436-172162-0000.hq.ogg", "s_libri3": L + "/5703-47212-0000.hq.ogg",
        "s_diar1": P + "/diarizationExample.wav", "s_diar2": P + "/diarizationExample2.wav", "s_rec1": P + "/recording1.wav",
        "s_rec2": P + "/recording2.wav", "s_rec3": P + "/recording3.wav", "s_count": P + "/count.wav",
        "t_carnatic": E + "/223582__gopalkoduri__carnatic-varnam-by-vignesh-in-abhogi-raaga.mp3",
        "t_vivaldi": E + "/Vivaldi_Sonata_5_II_Allegro.wav", "t_flamenco": E + "/flamenco.mp3",
        "t_guitar": E + "/guitar_triads.flac", "t_mozart": E + "/mozart_c_major_30sec.wav", "t_musicbox": E + "/musicbox.wav",
        "t_dubstep": E + "/dubstep.wav", "t_hiphop": E + "/hiphop.mp3", "t_techno": E + "/techno_loop.wav",
    }
    for k, f in files.items():
        if os.path.exists(f): conv(f, os.path.join(s16, k + ".wav"))
    e16 = os.path.join(d, "esc16"); os.makedirs(e16, exist_ok=True)
    for f in sorted(glob.glob(os.path.join(d, "esc50/audio/*.wav"))):
        conv(f, os.path.join(e16, os.path.basename(f)))
    print("data ready in", d)


if A.fetch:
    fetch(A.fetch)
    sys.exit(0)
SRC = os.path.join(A.data, "src16")
ESC = os.path.join(A.data, "esc50")
OUT, SEED, SPLIT = A.out, A.seed, A.split
rng = random.Random(SEED)
nrng = np.random.default_rng(SEED)
os.makedirs(OUT, exist_ok=True)

def load(path):
    x, fs = sf.read(path, dtype="float32", always_2d=False)
    if x.ndim > 1: x = x.mean(axis=1)
    assert fs == FS, path
    return x

def rms_db(x):
    return 10 * np.log10(np.mean(x ** 2) + 1e-20)

def active_rms_db(x):
    # level of the active part (ignore pauses): mean power of the loudest 50 % of 50 ms blocks
    b = 800
    n = len(x) // b
    if n == 0: return rms_db(x)
    p = np.sort((x[: n * b].reshape(n, b) ** 2).mean(axis=1))[::-1]
    return 10 * np.log10(p[: max(1, n // 2)].mean() + 1e-20)

def set_level(x, spl):
    # full scale int16 = 1.0 here; dBFS = SPL - 102
    return x * 10 ** ((spl - 102 - active_rms_db(x)) / 20)

# ---------------------------------------------------------------- rooms -------
_rir = {}
def rir(room, dist, seed=0):
    key = (room, round(dist, 2), seed)
    if key in _rir: return _rir[key]
    if room == "home":
        dims, rt60 = [5.5, 4.6, 2.8], 0.45
        mic = [2.6, 2.2, 0.85]
    elif room == "hall":
        dims, rt60 = [14.0, 11.0, 4.5], 1.0
        mic = [5.0, 5.0, 1.0]
    else:
        raise ValueError(room)
    e_abs, max_order = pra.inverse_sabine(rt60, dims)
    r = pra.ShoeBox(dims, fs=FS, materials=pra.Material(e_abs), max_order=min(max_order, 25))
    rr = random.Random(zlib.crc32(repr(key).encode()))  # stable between runs
    ang = rr.uniform(0, 2 * np.pi)
    src = [mic[0] + dist * np.cos(ang), mic[1] + dist * np.sin(ang), mic[2] + rr.uniform(-0.1, 0.3)]
    src[0] = min(max(src[0], 0.2), dims[0] - 0.2)
    src[1] = min(max(src[1], 0.2), dims[1] - 0.2)
    r.add_source(src)
    r.add_microphone(np.array(mic)[:, None])
    r.compute_rir()
    h = np.array(r.rir[0][0], dtype=np.float64)
    d = np.linalg.norm(np.array(src) - np.array(mic))
    # pyroomacoustics: direct path amplitude ≈ 1/d already (1 m reference)
    _rir[key] = (h.astype(np.float32), d)
    return _rir[key]

def place(x, spl1m, room, dist):
    """Source with level spl1m (dB SPL of the direct sound at 1 m) at dist in room."""
    h, d = rir(room, dist)
    y = fftconvolve(set_level(x, spl1m), h)[: len(x)]
    return y.astype(np.float32)

def lowpass(x, fc):
    sos = butter(4, fc, fs=FS, output="sos")
    return sosfilt(sos, x).astype(np.float32)

# -------------------------------------------------------------- materials -----
music = {os.path.basename(f)[:-4]: f for f in sorted(glob.glob(SRC + ("/m_*.wav" if SPLIT == "dev" else "/t_*.wav")))}
speech_files = sorted(glob.glob(SRC + "/s_*.wav"))
speech_files += sorted(glob.glob(os.path.join(A.data, "pyaa/pyAudioAnalysis/data/speechEmotion/*.wav")))
_cache = {}
def L(path):
    if path not in _cache:
        x = load(path) if (path.startswith(SRC) or "esc16" in path) else None
        if x is None:
            import tempfile
            t = tempfile.mktemp(suffix=".wav")
            conv(path, t)
            x = load(t); os.remove(t)
        _cache[path] = x
    return _cache[path]

def excerpt(x, n, rr):
    if len(x) <= n:
        reps = int(np.ceil(n / len(x)))
        return np.tile(x, reps)[:n]
    start = rr.randint(0, len(x) - n)
    return x[start: start + n]

def speech_stream(n, rr):
    out = np.zeros(0, np.float32)
    while len(out) < n:
        s = L(rr.choice(speech_files))
        gap = np.zeros(int(rr.uniform(0.2, 0.9) * FS), np.float32)
        out = np.concatenate([out, s, gap])
    return out[:n]

def babble(n, rr, talkers=7):
    y = np.zeros(n, np.float32)
    for _ in range(talkers):
        s = speech_stream(n + FS, rr)
        off = rr.randint(0, FS)
        y += set_level(s[off: off + n], 60)
    return y

def fan_noise(n):
    w = nrng.standard_normal(n).astype(np.float32)
    # pinkish/brown rumble like a fan or AC
    sos = butter(2, [60, 1500], btype="band", fs=FS, output="sos")
    return sosfilt(sos, w).astype(np.float32)

def room_tone(n):
    return lowpass(nrng.standard_normal(n).astype(np.float32), 600)

def mic_chain(y):
    y = y + set_level(room_tone(len(y)), 32)  # quiet room ~32 dB SPL
    y = y + nrng.standard_normal(len(y)).astype(np.float32) * 10 ** ((33 - 102) / 20)  # INMP441 self-noise
    return np.clip(np.round(y * 32767), -32768, 32767).astype(np.int16)

esc_meta = [l.strip().split(",") for l in open(ESC + "/meta/esc50.csv").readlines()[1:]]
esc_by_cat = {}
for row in esc_meta:
    if (int(row[1]) <= 3) != (SPLIT == "dev"): continue
    esc_by_cat.setdefault(row[3], []).append(os.path.join(A.data, "esc16", row[0]))

def esc_stream(cat, n, rr):
    out = np.zeros(0, np.float32)
    files = esc_by_cat[cat][:]
    rr.shuffle(files)
    i = 0
    while len(out) < n:
        x = L(files[i % len(files)]); i += 1
        # ESC clips are padded with digital silence: trim it
        nz = np.nonzero(np.abs(x) > 1e-4)[0]
        if len(nz) == 0: continue
        x = x[nz[0]: nz[-1] + 1]
        gap = np.zeros(int(rr.uniform(0.0, 1.5) * FS), np.float32)
        out = np.concatenate([out, x, gap])
    return out[:n]

meta = []
def save(name, kind, y, music_start=None, music_end=None, note=""):
    sf.write(f"{OUT}/{name}.wav", mic_chain(y), FS, subtype="PCM_16")
    meta.append(dict(name=name, kind=kind, start=music_start, end=music_end, note=note))

PRE, MUS, POST = 6.0, 20.0, 8.0
N = int((PRE + MUS + POST) * FS)
def music_seg(key, rr):
    x = L(music[key])
    return excerpt(x, int(MUS * FS), rr)

def with_music(bg, m):
    y = bg.copy()
    a = int(PRE * FS)
    y[a: a + len(m)] += m
    return y

# ------------------------------------------------------------- positives -----
for key in music:
    rr = random.Random(f"{SEED}{key}")
    m = music_seg(key, rr)
    z = np.zeros(N, np.float32)
    save(f"pos_quiet_med_{key}", "pos", with_music(z, place(m, 58, "home", 0.5)), PRE, PRE + MUS, "phone 0.5 m, ~64 dB at mic")
    save(f"pos_quiet_soft_{key}", "pos", with_music(z, place(m, 52, "home", 0.5)), PRE, PRE + MUS, "phone 0.5 m, ~58 dB")
    save(f"pos_quiet_loud_{key}", "pos", with_music(z, place(m, 68, "home", 0.6)), PRE, PRE + MUS, "speaker 0.6 m, ~72 dB")
    fan = place(fan_noise(N), 50, "home", 1.5)
    save(f"pos_fan_{key}", "pos", with_music(fan, place(m, 60, "home", 0.5)), PRE, PRE + MUS, "fan 1.5 m + phone")
    talk = place(speech_stream(N, rr), 58, "home", 2.5)
    save(f"pos_talk_{key}", "pos", with_music(talk, place(m, 62, "home", 0.5)), PRE, PRE + MUS, "people talking 2.5 m + phone")
    bab = place(babble(N, rr), 70, "hall", 4.0)
    save(f"pos_booth_{key}", "pos", with_music(bab, place(m, 74, "hall", 0.4)), PRE, PRE + MUS, "booth babble + phone 0.4 m")
    save(f"dc_far_{key}", "dontcare", with_music(z, place(m, 66, "home", 2.5)), PRE, PRE + MUS, "pure music 2.5 m")
    # a break in the song: 5 s of only the singer (here a talking voice: the hardest case) at
    # the song's loudness, then the band again — must be one dance without a stop
    voice = speech_stream(int(5 * FS), rr)
    brk = m.copy()
    a, b = int(8 * FS), int(13 * FS)
    brk[a:b] = \
        voice * (np.sqrt(np.mean(m ** 2)) / (np.sqrt(np.mean(voice ** 2)) + 1e-9))
    save(f"pos_break_{key}", "pos", with_music(z, place(brk, 58, "home", 0.5)), PRE, PRE + MUS,
         "8 s band, 5 s singer only, 7 s band")

# ------------------------------------------------------------- negatives -----
NN = int(40 * FS)
cats = sorted(esc_by_cat)
for cat in cats:
    for k in range(2):
        rr = random.Random(f"{SEED}{cat}{k}")
        x = esc_stream(cat, NN, rr)
        spl = rr.uniform(58, 72)
        dist = rr.choice([0.5, 1.0, 2.0])
        save(f"neg_esc_{cat}_{k}", "neg", place(x, spl, "home", dist), note=f"{cat} {spl:.0f} dB @{dist} m")

for k in range(6):
    rr = random.Random(f"{SEED}speech{k}")
    s = speech_stream(NN, rr)
    spl, dist = [(60, 0.6), (66, 0.6), (60, 2.0), (70, 1.0), (56, 0.4), (64, 1.5)][k]
    save(f"neg_speech_{k}", "neg", place(s, spl, "home", dist), note=f"talking {spl} dB @{dist} m")

for key in music:  # TV / YouTube: speech with background music, laptop 2 m
    rr = random.Random(f"{SEED}tv{key}")
    s = set_level(speech_stream(NN, rr), 60)
    m = set_level(excerpt(L(music[key]), NN, rr), 60 - rr.uniform(9, 14))
    save(f"neg_tv_{key}", "neg", place(s + m, 66, "home", 2.0), note="video: speech + background music, 2 m")

for key in music:  # the neighbour's music through the wall
    rr = random.Random(f"{SEED}wall{key}")
    m = lowpass(excerpt(L(music[key]), NN, rr), 700)
    save(f"neg_wall_{key}", "neg", place(m, 50, "home", 3.0), note="neighbour music through wall")

for k in range(3):
    rr = random.Random(f"{SEED}bab{k}")
    save(f"neg_babble_{k}", "neg", place(babble(NN, rr), 68 + 3 * k, "hall", 4.0), note="booth babble")

for i, key in enumerate(list(music)[::2]):  # babble + neighbour booth's music far away
    rr = random.Random(f"{SEED}nb{key}")
    bab = place(babble(NN, rr), 70, "hall", 4.0)
    m = place(excerpt(L(music[key]), NN, rr), 74, "hall", 7.0)
    save(f"neg_boothnb_{key}", "neg", bab + m, note="booth babble + neighbour booth music 7 m")

# metronome and clock-like clicks
for k, bpm in enumerate([60, 100, 140]):
    t = np.arange(NN) / FS
    y = np.zeros(NN, np.float32)
    per = 60.0 / bpm
    for b in np.arange(0, 40, per):
        i = int(b * FS)
        n = int(0.012 * FS)
        env = np.exp(-np.arange(n) / (0.002 * FS))
        y[i: i + n] += (nrng.standard_normal(n) * env).astype(np.float32)
    save(f"neg_metronome_{bpm}", "neg", place(y, 66, "home", 0.5), note="metronome clicks")

# quiet room, long
save("neg_quiet_room", "neg", np.zeros(int(180 * FS), np.float32), note="3 min quiet room")
fan = place(fan_noise(int(120 * FS)), 62, "home", 1.0)
save("neg_fan_long", "neg", fan, note="2 min fan")

json.dump(meta, open(f"{OUT}/meta.json", "w"), indent=1)
print(len(meta), "streams")
