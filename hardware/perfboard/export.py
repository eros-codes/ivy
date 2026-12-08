"""Writes board.json for the 3D viewer: both boards, parts, pins, connections and the build steps.
python3 export.py final_placement.json board.json"""
import json
import re
import sys

import perf
import stack

COLS = "ABCDEFGHIJKLMNOP"
UP = "طبقه‌ی بالا"
LO = "طبقه‌ی پایین"


def hname(h):
    return "%s%d" % (COLS[h[0]], h[1] + 1)


PAD_NOTES = {
    "POWER": " BAT+ از OUT+ شارژر می‌آید. کلید کشویی: پایه‌ی وسط به SW-b و یکی از پایه‌های کناری به SW-a (پایه‌ی سوم آزاد). "
             "BOOST IN+ به ورودی + برد MT3608 و BOOST OUT+ به خروجی + آن. منفی شارژر و منفی‌های MT3608 به دو پد GND.",
    "MIC": " پایه‌ی L/R میکروفون را همان‌جا روی خود ماژول به GND وصل کن.",
    "PROG": " برای پروگرام: TX برد به RX مبدل USB، RX برد به TX مبدل، و GND مشترک. برای بوت، BOOT را نگه دار و RESET را بزن.",
    "SPEAKER": " مثبت اسپیکر به SPK+ (پنج ولت) و منفی‌اش به SPK-.",
    "MOTOR": " سیم قرمز موتور به M+ و آبی/مشکی به M-.",
}

KIND_FA = {
    "res": "مقاومت", "diode": "دیود", "capd": "خازن عدسی", "to92": "ترانزیستور", "to220": "ماسفت", "cap": "خازن",
    "tact": "دکمه", "ldr": "LDR", "esp": "ESP", "ads": "ADS1115", "bmi": "BMI160", "pad": "پد سیم", "link": "سوکت",
    "linkm": "هدر نری",
}
ISO = lambda s: "⁦%s⁩" % s  # keep latin runs left-to-right inside Persian text


class Names:
    """hole names: L uses its own grid, U its own (A1 = U's corner over L's (UX, yU))."""

    def __init__(self, yU):
        self.yU = yU

    def lo(self, h):
        return hname(h)

    def up(self, h):
        return hname((h[0] - stack.UX, h[1] - self.yU))


def run_of(p, nm):
    """'ستون C ردیف ۹ تا ۱۶' style text for a 1xN row of pins"""
    xs = sorted({q["x"] for q in p.pins})
    ys = sorted({q["y"] for q in p.pins})
    return "%s تا %s" % (nm((xs[0], ys[0])), nm((xs[-1], ys[-1])))


def module_text(p, nm, where):
    o = p.orient
    names = [q["name"] for q in p.pins]
    first = next(q for q in p.pins if q["name"] in ("VDD", "VIN"))
    last = p.pins[-1] if first is p.pins[0] else p.pins[0]
    if o["vert"]:
        side = "راستِ" if o["sgn"] > 0 else "چپِ"
    else:
        side = "پایینِ" if o["sgn"] > 0 else "بالای"
    return ("ماژول را%s رو به بالا (قطعه‌هایش بیرون) طوری بگذار که پایه‌ی %s در %s و %s در %s بیفتد؛ بدنه‌اش %s ردیف پایه‌ها "
            "(در نمای رو A) می‌افتد. اگر با ماژول تو جور درنمی‌آید (بدنه سمت دیگر می‌افتد)، لحیم نکن و خبرم کن."
            % (where, ISO(first["name"]), ISO(nm((first["x"], first["y"]))), ISO(last["name"]),
               ISO(nm((last["x"], last["y"]))), side))


def steps_for(st, b, conns, uparts, uconns):
    N = Names(st.yU)
    steps = []
    parts = {p.ref: p for p in b.parts}

    def add(title, text, refs=(), conn_ids=(), side=None, phase="", modules=(), solo=None, lvl=0):
        steps.append(dict(title=title, text=text, refs=list(refs), conns=list(conn_ids), side=side, phase=phase,
                          modules=list(modules), solo=solo, lvl=lvl, assemble=(lvl == 1 and not solo)))

    def pins_txt(p):
        return "، ".join(ISO("%s=%s" % (pn["name"], hname((pn["x"], pn["y"])))) for pn in p.pins)

    other = {"A": "B", "B": "A"}
    ux, uy = stack.UX, st.yU
    add("بُرش دو برد",
        "از پرف‌بورد دو تکه ببُر: %s، یک تکه‌ی %d ستون × %d ردیف سوراخ (%.1f × %.1f میلی‌متر)؛ %s، یک تکه‌ی %d × %d سوراخ "
        "(%.1f × %.1f میلی‌متر). گوشه‌ی A1 هر کدام را روی هر دو رو با ماژیک علامت بزن: وقتی رو A جلوی توست و سمت دوربین "
        "ESP بالاست، A1 گوشه‌ی بالا‑چپ است. %s روی %s می‌نشیند و A1 آن درست بالای %s می‌افتد."
        % (LO, st.W, st.H, st.W * perf.P, st.H * perf.P, UP, stack.UW, stack.UH, stack.UW * perf.P,
           stack.UH * perf.P, UP, LO, ISO(hname((ux, uy)))), phase="آماده‌سازی")
    # ------------------------------------------------------------------ U
    add("سوکت‌های ESP", "%s: دو هدر مادگی ۱×۸ رو A، در ستون‌های A و J (ستون‌های کناری)، ردیف ۱ تا ۸. از رو B لحیم کن. "
        "بهتر است ESP را تویشان بگذاری و بعد لحیم کنی تا صاف بنشینند، بعد ESP را دربیاور." % UP,
        refs=["U1"], side="A", phase=UP, solo="U", lvl=1)
    add("نری‌های رابط", "%s: دو هدر نری ۱×۸ در ستون‌های B و I (کنار سوکت‌ها، رو به داخل)، ردیف ۱ تا ۸. برعکسِ معمول: "
        "اول پلاستیک هر هدر را روی میز فشار بده تا تا سر پایه‌های کوتاه بالا برود (پایه‌ها از بالا هم‌سطح پلاستیک شوند). بعد پایه‌ها را از رو A "
        "رد کن تا پلاستیک رو A بنشیند و حدود ۷ میلی‌متر پایه از رو B بیرون بزند. برد را رو A روی میز بگذار و از رو B لحیم کن؛ "
        "یک هدر مادگی ۱×۸ یدکی روی پایه‌های بلند بزن تا موقع لحیم صاف و موازی بمانند." % UP, refs=["X2"], side="A", phase=UP, solo="U", lvl=1)
    add("پل‌های لحیم %s" % UP, "%s: رو B هر پایه‌ی سوکت ESP را با یک قطره لحیم به پایه‌ی نری کنارش وصل کن، ۱۶ پل: "
        "در هر ردیف A↔B و J↔I. پل‌ها نباید به ردیف بالا یا پایین بچسبند." % UP,
        conn_ids=list(range(len(conns), len(conns) + len(uconns))), side="B", phase=UP, solo="U", lvl=1)
    # ---------------------------------------------------------------- L parts
    disc = [p for p in b.parts if p.kind in ("res", "diode", "to92", "cap", "capd", "tact", "ldr", "to220")]
    order = sorted(disc, key=lambda p: (p.side == "B", max(bd["z1"] for bd in p.bodies), p.ref))
    for p in order:
        extra = ""
        up = any(bd["shape"] == "cylz" for bd in p.bodies) and p.kind in ("res", "diode")
        if up:
            extra += " ایستاده (سنجاقی): بدنه روی سوراخ %s و پایه‌ی بالایی برمی‌گردد به %s." % (
                ISO(hname((p.pins[0]["x"], p.pins[0]["y"]))), ISO(hname((p.pins[1]["x"], p.pins[1]["y"]))))
        if p.kind == "to220":
            extra += (" نوشته‌اش رو به خودت و پایه‌ها پایین بگیر: از چپ G، D، S. پایه‌ها را درست جایی که از بدنه بیرون "
                      "می‌آیند ۹۰ درجه خم کن و بدنه را رو به جلو صاف روی برد بخوابان؛ نوشته رو به بالا و پشت فلزی رو به برد. "
                      "پشت فلزی به Drain وصل است و زیرش چند سوراخ GND هست: قبل از گذاشتن، دو لایه چسب برق روی برد زیر بدنه "
                      "بچسبان. اضافه‌ی پایه‌ها را بعد از لحیم از رو B ببُر؛ زبانه‌ی فلزی سوراخ‌دار را نبُر.")
        if p.kind == "tact":
            extra += " پایه‌ها ۶٫۵×۴٫۵ میلی‌متر است و سوراخ‌ها ۷٫۶×۵٫۱؛ پایه‌ها را کمی باز کن تا جا برود."
        if p.kind == "diode":
            extra += " نوار دیود (کاتد) سمت پایه‌ی K."
        if p.kind == "cap":
            extra += " پایه‌ی بلند (+) در سوراخ +."
        if p.kind == "capd":
            extra += " خازن عدسی ۱۰ نانو (کد 103)؛ جهت ندارد."
        if p.ref == "R7":
            extra += " مقاومت بالاکش RX: وقتی برد پروگرام وصل نیست، پایه‌ی RX را بالا نگه می‌دارد."
        if p.kind == "to92":
            extra += " سمت صاف ترانزیستور رو به همان سمتی که در مدل می‌بینی؛ E و B و C را چک کن."
        if p.kind == "ldr":
            extra += " سرش را حدود ۴ میلی‌متر بالاتر از برد نگه دار."
        where = "رو A بگذار، از رو B" if p.side == "A" else "رو B (زیر برد) بگذار، از رو A"
        add("%s %s %s" % (KIND_FA[p.kind], p.ref, p.value or p.title),
            "%s: %s لحیم کن و پایه‌ها را کوتاه کن. پایه‌ها: %s.%s" % (LO, where, pins_txt(p), extra),
            refs=[p.ref], side=p.side, phase=LO + " · قطعه‌ها")
    # ---------------------------------------------------------- L sockets
    x1 = parts["X1"]
    add("سوکت‌های رابط", "%s: دو هدر مادگی ۱×۸ رو A، در ستون‌های %s و %s، ردیف %d تا %d (هفت ستون فاصله). %s را قالب کن: "
        "دو هدر مادگی را روی نری‌های آن بزن، پایه‌هایشان را در این سوراخ‌ها بگذار (ستون A %s بالای ستون %s) و از رو B لحیم کن. "
        "بعد %s را بیرون بکش. این‌طوری دو طبقه دقیقاً روی هم جا می‌افتند." % (
            LO, COLS[ux + 1], COLS[ux + 8], uy + 1, uy + 8, UP, UP, COLS[ux], UP), refs=["X1"], side="A",
        phase=LO + " · هدرها")
    m1 = parts["M1"]
    add("سوکت ADS1115", "%s: هدر مادگی ۱×۱۰ رو A، از %s. از رو B لحیم کن. خود ماژول را هنوز نگذار — زیرش قطعه هست."
        % (LO, ISO(run_of(m1, hname))), refs=["M1"], side="A", phase=LO + " · هدرها")
    m2 = parts["M2"]
    if m2.orient["socket"]:
        add("سوکت BMI160", "%s: هدر مادگی ۱×۷ رو A، از %s. از رو B لحیم کن." % (LO, ISO(run_of(m2, hname))),
            refs=["M2"], side="A", phase=LO + " · هدرها")
    # ------------------------------------------------------ L connections
    for side in "AB":
        if side == "B" and not m2.orient["socket"]:
            add("ماژول BMI160", "%s %s پایه‌های هدرش را از رو A در سوراخ‌ها بگذار و از رو B لحیم کن (برای همیشه). این کار قبل از اتصال‌های رو B است، چون چند مسیر به پایه‌هایش می‌رسد."
                % (LO + ":", module_text(m2, hname, "")), refs=["M2"], modules=["M2"], side="A",
                phase=LO + " · ماژول‌ها")
        cs = [(i, c) for i, c in enumerate(conns) if c["side"] == side]
        ph = LO + " · اتصال‌های رو " + side
        bridges = [(i, c) for i, c in cs if c["kind"] == "bridge"]
        trails = [(i, c) for i, c in cs if c["kind"] == "trail"]
        wires = [(i, c) for i, c in cs if c["kind"] == "wire"]
        if bridges:
            add("پل‌های لحیم رو %s" % side,
                "%s: این %d جفت سوراخ کنار هم را روی %s با یک قطره لحیم (یا یک تکه پایه‌ی بریده‌شده) به هم وصل کن: %s."
                % (LO, len(bridges), side, "، ".join(ISO("%s‑%s" % (hname(c["path"][0]), hname(c["path"][1])))
                                                   for _, c in bridges)),
                conn_ids=[i for i, _ in bridges], side=side, phase=ph)
        for i, c in trails:
            add("مسیر لحیم %s رو %s" % (c["net"], side),
                "%s: روی %s یک مسیر لحیم (یا سیم لخت) بکش: %s." % (LO, side, ISO(" → ".join(hname(h) for h in c["path"]))),
                conn_ids=[i], side=side, phase=ph)
        for i, c in wires:
            add("سیم %s رو %s" % (c["net"], side),
                "%s: روی %s یک سیم نازک روکش‌دار از %s به %s." % (LO, side, ISO(hname(c["path"][0])), ISO(hname(c["path"][1]))),
                conn_ids=[i], side=side, phase=ph)
    # ------------------------------------------------------------ modules
    add("ماژول ADS1115", "%s: %s" % (LO, module_text(m1, hname, " در سوکتش")), modules=["M1"], side="A",
        phase="ماژول‌ها")
    if m2.orient["socket"]:
        add("ماژول BMI160", "%s: %s" % (LO, module_text(m2, hname, " در سوکتش")), modules=["M2"], side="A",
            phase="ماژول‌ها")
    # ----------------------------------------------------------- off-board
    groups = {}
    for p in b.parts:
        if p.kind == "pad":
            groups.setdefault(p.note, []).append(p)
    for g, ps in groups.items():
        note = re.sub(r"([A-Za-z0-9][A-Za-z0-9\-/ ]*[+\-])(?![A-Za-z0-9])", "⁦\\1⁩", PAD_NOTES.get(g, ""))
        add("سیم‌های %s" % g, LO + ": " + "، ".join("⁦%s → %s⁩" % (p.title[len(g) + 1:], hname((p.pins[0]["x"], p.pins[0]["y"])))
                                                  for p in ps) + "." + note,
            refs=[p.ref for p in ps], side="B", phase="سیم‌های بیرونی")
    add("سوار کردن طبقه‌ها", "قبل از سوار کردن، با مولتی‌متر روی هر دو برد بین 3V3، 5V و GND اتصال کوتاه نباشد. بعد نری‌های %s را "
        "در سوکت‌های رابط %s فرو کن؛ ستون A آن بالای ستون %s %s است و سمت ردیف ۱ هر دو یکی است."
        % (UP, LO, COLS[ux], LO), refs=[], modules=[], side="A", phase="پایان", lvl=1)
    add("ESP را جا بزن", "ESP32-S3-CAM را در سوکت‌های %s بگذار، دوربین سمت ردیف ۱. یک بار دیگر بین 3V3، 5V و GND را چک کن."
        % UP, modules=["U1"], side="A", phase="پایان")
    return steps


def check_upper(b, uparts, uconns):
    """U: every ESP pin joined to the male pin of the same net, nothing else; the male pins land
    on L's link sockets with the same nets."""
    esp, male = uparts
    pins = {}
    for p in uparts:
        for pn in p.pins:
            h = (pn["x"], pn["y"])
            assert h not in pins, ("hole used twice on U", h)
            pins[h] = (p.ref, pn)
    used = set()
    for c in uconns:
        a, bb = (tuple(h) for h in c["path"])
        assert abs(a[0] - bb[0]) + abs(a[1] - bb[1]) == 1
        assert pins[a][1]["net"] == pins[bb][1]["net"] == c["net"], ("U bridge net", c)
        assert {pins[a][0], pins[bb][0]} == {"U1", "X2"}, c
        assert a not in used and bb not in used, ("U hole bridged twice", c)
        used |= {a, bb}
    assert len(used) == 32, len(used)
    link = next(p for p in b.parts if p.kind == "link")
    lp = {(pn["x"], pn["y"]): pn for pn in link.pins}
    for pn in male.pins:
        q = lp[(pn["x"], pn["y"])]
        assert q["net"] == pn["net"] and q["name"] == pn["name"], ("male pin lands on the wrong socket", pn, q)
    assert len(lp) == len(male.pins) == 16
    print("upper board ok: 16 bridges, male pins land on the matching sockets")


def main(placement, out):
    c, meta = stack.load(placement)
    st = stack.Stack(meta["W"], meta["H"], meta["yU"])
    b = st.build(c)
    ren = {"C1": "CAP", "C2": "CAP2", "D1": "D-SPK", "D2": "D-MOT"}
    for p in b.parts:
        p.ref = ren.get(p.ref, p.ref)
    errs = b.problems()
    assert not errs, errs
    conns, cost = perf.route_mix(b)
    check(b, conns)
    uparts, uconns = stack.upper(st.yU)
    check_upper(b, uparts, uconns)
    N = Names(st.yU)
    parts = []
    for lvl, ps in ((0, b.parts), (1, uparts)):
        nm = N.lo if lvl == 0 else N.up
        for p in ps:
            parts.append(dict(ref=p.ref, kind=p.kind, side=p.side, title=p.title, value=p.value, note=p.note, lvl=lvl,
                              pins=[dict(pn, hole=nm((pn["x"], pn["y"]))) for pn in p.pins], bodies=p.bodies))
    allc = [dict(cn, lvl=0, names=[N.lo(tuple(h)) for h in cn["path"]]) for cn in conns] + \
           [dict(cn, lvl=1, names=[N.up(tuple(h)) for h in cn["path"]]) for cn in uconns]
    steps = steps_for(st, b, conns, uparts, uconns)
    data = dict(W=st.W, H=st.H, pitch=perf.P, cols=COLS, parts=parts, conns=allc, colors=perf.NET_COLOR,
                steps=steps, errors=errs, cost=cost,
                upper=dict(x0=stack.UX, y0=st.yU, W=stack.UW, H=stack.UH, gap=stack.GAP))
    json.dump(data, open(out, "w"), ensure_ascii=False)
    print("conns", len(conns), "+", len(uconns), "steps", len(steps), "cost %.1f" % cost)


def check(b, conns):
    """independent connectivity check: union the holes joined by the connections and the parts,
    then every net must be one piece and no two nets may touch."""
    par = {}

    def f(k):
        while par.setdefault(k, k) != k:
            par[k] = par[par[k]]
            k = par[k]
        return k

    def u(a, c):
        par[f(a)] = f(c)

    net_of = {}
    for p in b.parts:
        names = {pn["name"]: pn for pn in p.pins}
        for pn in p.pins:
            h = (pn["x"], pn["y"])
            net_of.setdefault(h, set()).add(pn["net"] or "NC")
        for g in p.groups:
            for n in g[1:]:
                u((names[g[0]]["x"], names[g[0]]["y"]), (names[n]["x"], names[n]["y"]))
    for cn in conns:
        assert cn["kind"] != "fail", cn
        path = [tuple(h) for h in cn["path"]]
        for h in path:
            net_of.setdefault(h, set()).add(cn["net"])
        for a, c in zip(path, path[1:]):
            if cn["kind"] != "wire":
                assert abs(a[0] - c[0]) + abs(a[1] - c[1]) == 1, cn
            u(a, c)
    for h, ns in net_of.items():
        ns = ns - {"NC"} if len(ns) > 1 else ns
        assert len(ns) == 1, ("short at", h, ns)
    pieces = {}
    for h, ns in net_of.items():
        n = next(iter(ns))
        if n == "NC":
            continue
        pieces.setdefault(n, set()).add(f(h))
    bad = {n: len(s) for n, s in pieces.items() if len(s) > 1}
    assert not bad, ("open nets", bad)
    cov = {s: b.covered(s) for s in "AB"}
    for cn in conns:
        for h in cn["path"]:
            assert tuple(h) not in cov[cn["side"]], ("trail under a part", cn)
    att = perf.attach_sides(b)
    for cn in conns:
        for h in (cn["path"][0], cn["path"][-1]) if cn["kind"] == "wire" else cn["path"]:
            h = tuple(h)
            if h in att:
                assert cn["side"] in att[h], ("soldered on a side the pin can't be reached", cn, h)
    for cn in conns:
        if cn["kind"] == "wire":
            continue
        for a, c in zip(cn["path"], cn["path"][1:]):
            mx, my = (a[0] + c[0]) / 2, (a[1] + c[1]) / 2
            for p in b.parts:
                if p.side != cn["side"]:
                    continue
                for bd in p.bodies:
                    if b.low(bd) and bd["x0"] - 0.25 < mx < bd["x1"] + 0.25 and bd["y0"] - 0.25 < my < bd["y1"] + 0.25:
                        raise AssertionError(("trail under", p.ref, cn))
    print("check ok: %d nets, no shorts, no opens" % len(pieces))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
