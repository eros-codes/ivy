#!/usr/bin/env python3
"""
sleep_test.py - automatic test of the sleep rules on the real robot (update 42)

    python sleep_test.py --port COM5
    python sleep_test.py --port COM5 --only 1,2,3      (only some of the tests)
    python sleep_test.py --list                        (what each test checks)

Close the PlatformIO monitor first (only one program can use the port).
Point the camera at a wall for tests 12 and 13 (a daytime nap waits until nobody moves).
Don't touch the robot while it runs (~35 minutes).

It uses the serial test commands of update 42: T=... (the clock), LIGHT=... (a fake room light),
IDLE=... ("nobody touched it for N minutes"), SLEPT=... ("it has slept N hours longer"),
TESTMODE=1 (no meals / bath in the middle), TAP / PET, STATUS, ROUTINE.
At the end it gives back the real sensor (LIGHT=AUTO), the real time and TESTMODE=0.

Everything that goes over the cable is written to sleep_test_<date>_<time>.log - send that file.
"""
import argparse
import datetime
import os
import queue
import re
import sys
import threading
import time

try:
    import serial
except ImportError:
    sys.exit("pip install pyserial")

AWAKE = ("IDLE", "ENGAGED")


class Robot:
    def __init__(self, port, baud, log):
        self.log = log
        self.q = queue.Queue()
        s = serial.Serial()
        s.port, s.baudrate, s.timeout = port, baud, 0.2
        s.dtr = False  # opening the port must not reset the ESP
        s.rts = False
        try:
            s.open()
        except (serial.SerialException, OSError):  # a port without modem lines
            s = serial.Serial()
            s.port, s.baudrate, s.timeout = port, baud, 0.2
            s.open()
        self.s = s
        self.alive = True
        threading.Thread(target=self._reader, daemon=True).start()

    def _reader(self):
        buf = b""
        while self.alive:
            try:
                chunk = self.s.read(256)
            except serial.SerialException as e:
                self.note("!! serial error: %s" % e)
                self.alive = False
                return
            if not chunk:
                continue
            buf += chunk
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode("utf-8", errors="replace").rstrip("\r")
                self.log.write("%s < %s\n" % (stamp(), text))
                self.log.flush()
                self.q.put(text)

    def note(self, text):
        self.log.write("%s # %s\n" % (stamp(), text))
        self.log.flush()

    def drain(self):
        while not self.q.empty():
            self.q.get_nowait()

    def collect(self, quiet=0.7, longest=4.0):
        lines, t_end, last = [], time.time() + longest, time.time()
        while time.time() < t_end:
            try:
                lines.append(self.q.get(timeout=0.1))
                last = time.time()
            except queue.Empty:
                if lines and time.time() - last > quiet:
                    break
        return lines

    def raw(self, text):
        self.log.write("%s > %s\n" % (stamp(), text))
        self.log.flush()
        self.s.write((text + "\r\n").encode())

    def send(self, cmd, quiet=0.7, longest=4.0):
        # asleep, the first characters only wake it up (update 41): a blank line first
        self.drain()
        self.s.write(b"    \r\n")
        time.sleep(0.25)
        self.s.write(b"    \r\n")
        time.sleep(0.15)
        self.drain()
        self.raw(cmd)
        return self.collect(quiet, longest)

    def status(self):
        for _ in range(3):
            st = parse_status(self.send("STATUS"))
            if st:
                return st
            time.sleep(1)
        raise TestError("no answer to STATUS")


class TestError(Exception):
    pass


def stamp():
    return datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]


R_MAIN = re.compile(r"^(\d\d):(\d\d):(\d\d) state=(\S+) face=(\S+) .*?e=([\d.]+).*?light=([\d.]+).*?lids=([\d.]+)")
R_WAKE = re.compile(r"waking=(\S+?)\(")
R_SLEEP = re.compile(r"^sleep: clock=(\S+) night=(\d) light=\S+ dark=(\d) sleep-time=(\d) idle=(\d+)m slept=([\d.]+)h.*?awake because: (.*)$")
R_EVENT = re.compile(r"^\s+(\d\d:\d\d:\d\d) (.*)$")


def parse_status(lines):
    st = {"events": []}
    for ln in lines:
        m = R_MAIN.match(ln)
        if m:
            st.update(clock="%s:%s:%s" % m.group(1, 2, 3), minute=int(m.group(1)) * 60 + int(m.group(2)),
                      state=m.group(4), face=m.group(5), energy=float(m.group(6)), light=float(m.group(7)),
                      lids=float(m.group(8)))
            continue
        m = R_WAKE.search(ln)
        if m and ln.startswith("gravity"):
            st["waking"] = m.group(1)
            continue
        m = R_SLEEP.match(ln)
        if m:
            st.update(night=m.group(2) == "1", dark=m.group(3) == "1", sleeptime=m.group(4) == "1",
                      idle=int(m.group(5)), slept=float(m.group(6)), why=m.group(7).strip())
            continue
        m = R_EVENT.match(ln)
        if m:
            st["events"].append((m.group(1), m.group(2)))
    return st if "state" in st and "why" in st else None


# ------------------------------------------------------------------ helpers --
class Run:
    def __init__(self, bot, day0):
        self.bot, self.day0 = bot, day0
        self.results = []

    def check(self, ok, what, detail=""):
        self.results.append((self.current, ok, what, detail))
        mark = "PASS" if ok else "FAIL"
        line = "  [%s] %s%s" % (mark, what, ("  (" + detail + ")") if detail else "")
        print(line)
        self.bot.note(line.strip())
        return ok

    def clock(self, day, hhmm):
        d = self.day0 + datetime.timedelta(days=day)
        cmd = "T=%s %s:00" % (d.strftime("%Y-%m-%d"), hhmm)
        out = self.bot.send(cmd)
        if not any("time set" in x for x in out):
            raise TestError("the clock wasn't set: %s" % " | ".join(out))
        time.sleep(1.5)

    def light(self, v):
        out = self.bot.send("LIGHT=%s" % v)
        if not any(x.startswith("light:") for x in out):
            raise TestError("LIGHT= not understood - is update 42 on the robot?")
        time.sleep(0.5)

    def wait(self, pred, timeout, poll=5.0):
        t0 = time.time()
        st = self.bot.status()
        while not pred(st):
            if time.time() - t0 > timeout:
                return None, time.time() - t0, st
            time.sleep(poll)
            st = self.bot.status()
        return st, time.time() - t0, st

    def stays(self, pred, seconds, poll=10.0):
        t0 = time.time()
        while time.time() - t0 < seconds:
            st = self.bot.status()
            if not pred(st):
                return False, st
            time.sleep(poll)
        return True, self.bot.status()

    def wake(self):
        st = self.bot.status()
        if st["state"] in AWAKE:
            return st
        self.bot.send("PET")
        st, _, last = self.wait(lambda s: s["state"] in AWAKE, 20, 2)
        if not st:
            raise TestError("a PET didn't wake it (state %s)" % last["state"])
        time.sleep(2)
        return st

    def asleep_by_dark_night(self, day, hhmm):
        self.wake()
        self.clock(day, hhmm)
        self.light(0)
        self.bot.send("IDLE=10")
        st, t, last = self.wait(lambda s: s["state"] == "SLEEP", 200, 5)
        if not st:
            raise TestError("didn't fall asleep in the dark at %s (state %s, why: %s)" % (hhmm, last["state"], last["why"]))
        return st


# ---------------------------------------------------------------- the tests --
TESTS = []


def test(n, title):
    def deco(fn):
        TESTS.append((n, title, fn))
        return fn
    return deco


@test(1, "23:30, the light on: stays up (not drowsy yet)")
def t1(r):
    r.wake()
    r.clock(0, "23:30")
    r.light(0.6)
    r.bot.send("IDLE=20")
    ok, st = r.stays(lambda s: s["state"] in AWAKE, 40, 8)
    r.check(ok, "no sleep with the light on before 02:00, untouched 20 min", "state %s" % st["state"])
    r.check(not st["sleeptime"] and "not-sleep-time" in st["why"], "STATUS: sleep-time=0 / not-sleep-time", st["why"])
    r.check(st["lids"] < 0.1, "lids open before midnight", "lids %.2f" % st["lids"])


@test(2, "23:30, the light off: a yawn ~1 min, asleep ~40 s later")
def t2(r):
    r.wake()
    r.clock(0, "23:32")
    r.light(0.6)
    r.bot.send("IDLE=20")
    time.sleep(3)
    r.light(0)
    t0 = time.time()
    st, t, last = r.wait(lambda s: s["state"] in ("DROWSY_SLEEP", "SLEEP"), 150, 3)
    r.check(st is not None and 40 <= t <= 110, "drowsy about a minute after the light went off", "%.0f s, state %s" % (t, last["state"]))
    st, t2_, last = r.wait(lambda s: s["state"] == "SLEEP", 90, 3)
    r.check(st is not None, "asleep soon after", "%.0f s after the light went off" % (time.time() - t0))


@test(3, "asleep at night, the light comes on: sleeps on")
def t3(r):
    st = r.bot.status()
    if st["state"] != "SLEEP":
        r.asleep_by_dark_night(0, "23:40")
    r.light(0.6)
    ok, st = r.stays(lambda s: s["state"] == "SLEEP", 90, 10)
    r.check(ok, "still asleep 90 s after the light came on", "state %s" % st["state"])


@test(4, "asleep at night: a tap only stirs, a pet wakes it")
def t4(r):
    st = r.bot.status()
    if st["state"] != "SLEEP":
        r.asleep_by_dark_night(0, "23:45")
    r.bot.send("TAP")
    time.sleep(4)
    st = r.bot.status()
    r.check(st["state"] == "SLEEP", "TAP: still asleep", "state %s" % st["state"])
    r.bot.send("PET")
    st, t, last = r.wait(lambda s: s["state"] in AWAKE, 15, 2)
    r.check(st is not None, "PET: awake", "state %s" % last["state"])
    if st:
        r.check(last.get("waking") == "drowsy", "woken in the night: drowsy", "waking=%s" % last.get("waking"))


@test(5, "the light off, then on again while yawning: awake again")
def t5(r):
    r.wake()
    r.clock(0, "23:50")
    r.light(0.6)
    r.bot.send("IDLE=5")
    time.sleep(2)
    r.light(0)
    st, t, last = r.wait(lambda s: s["state"] == "DROWSY_SLEEP", 150, 3)
    if not r.check(st is not None, "drowsy after the light went off", "state %s" % last["state"]):
        return
    r.light(0.6)
    st, t, last = r.wait(lambda s: s["state"] in AWAKE, 25, 2)
    r.check(st is not None, "the light on again: awake", "%.0f s, state %s" % (t, last["state"]))


@test(6, "00:30, the light on: awake but drowsy (lids down a bit, a yawn now and then)")
def t6(r):
    r.wake()
    r.clock(1, "00:30")
    r.light(0.6)
    r.bot.send("IDLE=20")
    time.sleep(8)
    st = r.bot.status()
    r.check(st["state"] in AWAKE, "awake after midnight with the light on", "state %s" % st["state"])
    r.check(st["lids"] >= 0.24, "lids a little down", "lids %.2f" % st["lids"])
    start = st["clock"]
    yawned, t0 = False, time.time()
    while time.time() - t0 < 200 and not yawned:
        time.sleep(15)
        st = r.bot.status()
        if st["state"] not in AWAKE:
            break
        yawned = any(e[1] == "sound Yawn" and e[0] >= start for e in st["events"])
    r.check(yawned, "a yawn within ~3 minutes")
    r.check(st["state"] in AWAKE, "still awake", "state %s" % st["state"])


@test(7, "02:30, the light on: sleeps anyway after a while untouched")
def t7(r):
    r.wake()
    r.clock(1, "02:30")
    r.light(0.6)
    r.bot.send("IDLE=10")
    st, t, last = r.wait(lambda s: s["state"] in ("DROWSY_SLEEP", "SLEEP"), 30, 3)
    r.check(st is not None, "drowsy (untouched 10 min after 02:00)", "state %s, why: %s" % (last["state"], last["why"]))
    st, t, last = r.wait(lambda s: s["state"] == "SLEEP", 120, 5)
    r.check(st is not None, "asleep with the light on", "state %s" % last["state"])
    if st:
        ok, st = r.stays(lambda s: s["state"] == "SLEEP", 60, 10)
        r.check(ok, "stays asleep with the light on")


@test(8, "woken at 02:30: asleep again after ~2 min untouched")
def t8(r):
    st = r.bot.status()
    if st["state"] != "SLEEP":
        r.wake()
        r.clock(1, "02:35")
        r.light(0.6)
        r.bot.send("IDLE=10")
        r.wait(lambda s: s["state"] == "SLEEP", 150, 5)
    r.bot.send("PET")
    st, t, last = r.wait(lambda s: s["state"] in AWAKE, 15, 2)
    if not r.check(st is not None, "PET: awake", "state %s" % last["state"]):
        return
    t0 = time.time()
    st, t, last = r.wait(lambda s: s["state"] in ("DROWSY_SLEEP", "SLEEP"), 240, 5)
    r.check(st is not None and t <= 200, "drowsy again within ~2-3 min", "%.0f s" % t)
    st, t, last = r.wait(lambda s: s["state"] == "SLEEP", 120, 5)
    r.check(st is not None, "asleep again", "%.0f s after the pet" % (time.time() - t0))


@test(9, "8 hours of sleep: up by itself, full energy; breakfast ~25 min later")
def t9(r):
    st = r.bot.status()
    if st["state"] != "SLEEP":
        r.asleep_by_dark_night(1, "02:40")
    r.clock(2, "05:00")  # a new day: the meals follow this morning's wake-up
    st = r.bot.status()
    r.check(st["state"] == "SLEEP", "05:00 after a short sleep: still asleep", "state %s" % st["state"])
    r.bot.send("SLEPT=8")
    st, t, last = r.wait(lambda s: s["state"] in AWAKE, 15, 2)
    if not r.check(st is not None, "up by itself after 8 h", "state %s" % last["state"]):
        return
    time.sleep(3)
    st = r.bot.status()
    r.check(st["energy"] >= 0.95, "full energy", "e=%.2f" % st["energy"])
    out = r.bot.send("ROUTINE")
    woke = next((x for x in out if x.startswith("woke up at")), "")
    bf = next((x for x in out if x.strip().startswith("breakfast")), "")
    m1 = re.search(r"(\d\d):(\d\d)", woke)
    m2 = re.search(r"(\d\d):(\d\d)", bf)
    if r.check(bool(m1 and m2), "ROUTINE shows the wake-up and breakfast", "%s / %s" % (woke, bf.strip())):
        w = int(m1.group(1)) * 60 + int(m1.group(2))
        b = int(m2.group(1)) * 60 + int(m2.group(2))
        r.check(15 <= b - w <= 35, "breakfast 25 +/- 10 min after waking", "%d min" % (b - w))


@test(10, "petted at 07:00 after 6.5 h: the morning (full energy)")
def t10(r):
    r.asleep_by_dark_night(3, "00:20")
    r.bot.send("SLEPT=6.5")
    r.clock(3, "07:00")
    time.sleep(3)
    st = r.bot.status()
    r.check(st["state"] == "SLEEP", "6.5 h: not up by itself yet", "state %s" % st["state"])
    r.bot.send("PET")
    st, t, last = r.wait(lambda s: s["state"] in AWAKE, 15, 2)
    if r.check(st is not None, "PET: awake", "state %s" % last["state"]):
        time.sleep(3)
        st = r.bot.status()
        r.check(st["energy"] >= 0.95, "the morning: full energy", "e=%.2f" % st["energy"])


@test(11, "asleep: a command over the cable wakes the chip, the next one is answered")
def t11(r):
    r.asleep_by_dark_night(3, "02:40")
    time.sleep(5)
    r.bot.drain()
    r.bot.raw("STATUS")
    first = r.bot.collect(0.8, 2.5)
    woke_msg = any("woke up for the serial line" in x for x in first)
    answered = any("state=" in x for x in first)
    r.check(woke_msg or answered, "first STATUS: the wake-up message (or, by luck, the answer)",
            "message" if woke_msg else ("answered" if answered else "nothing"))
    r.bot.raw("STATUS")
    second = r.bot.collect(0.8, 2.5)
    r.check(any("state=SLEEP" in x for x in second), "second STATUS answered (still asleep)")


@test(12, "daytime: the light off -> a nap; the light on -> up (camera at a wall!)")
def t12(r):
    r.wake()
    r.clock(4, "16:30")
    r.light(0.6)
    r.bot.send("IDLE=10")
    ok, st = r.stays(lambda s: s["state"] in AWAKE, 20, 5)
    r.check(ok, "day, the light on: no nap", "state %s" % st["state"])
    r.light(0)
    r.bot.send("IDLE=10")
    st, t, last = r.wait(lambda s: s["state"] in ("DROWSY_SLEEP", "SLEEP"), 420, 10)
    if not r.check(st is not None, "drowsy after ~5 min of dark", "%.0f s, state %s, why: %s" % (t, last["state"], last["why"])):
        return
    st, t, last = r.wait(lambda s: s["state"] == "SLEEP", 120, 5)
    if not r.check(st is not None, "a nap", "state %s" % last["state"]):
        return
    time.sleep(60)  # a light switched on in under a minute doesn't count
    r.light(0.6)
    st, t, last = r.wait(lambda s: s["state"] in AWAKE, 20, 2)
    r.check(st is not None, "the light on: up from the nap", "%.0f s, state %s" % (t, last["state"]))


@test(13, "a nap at 22:52 running past 23:00 is the night's sleep: the light doesn't wake it")
def t13(r):
    r.wake()
    r.clock(5, "22:52")
    r.light(0)
    r.bot.send("IDLE=10")
    st, t, last = r.wait(lambda s: s["state"] == "SLEEP", 480, 10)
    if not r.check(st is not None, "asleep in the dark", "state %s, why: %s" % (last["state"], last["why"])):
        return
    st, t, last = r.wait(lambda s: s["minute"] >= 23 * 60 + 1 or s["minute"] < 12 * 60, 600, 15)
    r.light(0.6)
    ok, st = r.stays(lambda s: s["state"] == "SLEEP", 60, 10)
    r.check(ok, "after 23:00 the light on: sleeps on", "state %s at %s" % (st["state"], st["clock"]))


def birthday_free(r, day0, days):
    """True when none of the test days is the robot's birthday (a party would get in the way)."""
    for d in range(days):
        date = day0 + datetime.timedelta(days=d)
        r.bot.send("T=%s 12:00:00" % date.strftime("%Y-%m-%d"))
        time.sleep(1)
        out = r.bot.send("BDAY")
        if any("TODAY" in x for x in out):
            return False
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--only", help="e.g. 1,2,3")
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    if a.list:
        for n, title, _ in TESTS:
            print("%2d  %s" % (n, title))
        return
    if not a.port:
        sys.exit("--port COM5 (or /dev/ttyUSB0)")
    only = {int(x) for x in a.only.split(",")} if a.only else None
    name = datetime.datetime.now().strftime("sleep_test_%Y-%m-%d_%H%M.log")
    log = open(name, "w", encoding="utf-8")
    bot = Robot(a.port, a.baud, log)
    print("log: %s" % os.path.abspath(name))
    print("Don't touch the robot. Camera at a wall for tests 12-13. Ctrl+C stops (the cleanup still runs).")
    run = Run(bot, datetime.date.today() + datetime.timedelta(days=1))
    run.current = 0
    t_start = time.time()
    try:
        time.sleep(1.5)
        out = bot.send("TESTMODE=1")
        if not any("test mode" in x for x in out):
            raise TestError("TESTMODE=1 not understood - upload update 42 first")
        bot.status()
        for shift in range(0, 60, 10):
            run.day0 = datetime.date.today() + datetime.timedelta(days=1 + shift)
            if birthday_free(run, run.day0, 6):
                break
        bot.note("test days start %s" % run.day0)
        for n, title, fn in TESTS:
            if only and n not in only:
                continue
            run.current = n
            print("\n%2d. %s" % (n, title))
            bot.note("=== test %d: %s" % (n, title))
            try:
                fn(run)
            except TestError as e:
                run.check(False, "stopped: %s" % e)
    except KeyboardInterrupt:
        print("\nstopped by Ctrl+C")
        bot.note("stopped by Ctrl+C")
    except TestError as e:
        print("\n%s" % e)
        bot.note(str(e))
    finally:
        print("\ncleanup: the real sensor, the real time, test mode off")
        try:
            bot.send("PET")
            time.sleep(1)
            bot.send("LIGHT=AUTO")
            bot.send("TESTMODE=0")
            now = datetime.datetime.now() + datetime.timedelta(milliseconds=400)
            bot.send(now.strftime("T=%Y-%m-%d %H:%M:%S"))
            bot.send("STATUS")
        except Exception as e:  # noqa: BLE001 - the summary must still be written
            bot.note("cleanup error: %s" % e)
        passed = sum(1 for x in run.results if x[1])
        failed = [x for x in run.results if not x[1]]
        summary = "\nRESULT: %d passed, %d failed  (%.0f min)" % (passed, len(failed), (time.time() - t_start) / 60)
        print(summary)
        for n, ok, what, detail in failed:
            print("  FAIL test %d: %s  %s" % (n, what, detail))
        bot.note(summary.strip())
        for n, ok, what, detail in failed:
            bot.note("FAIL test %d: %s  %s" % (n, what, detail))
        bot.alive = False
        time.sleep(0.3)
        log.close()
        print("send this file: %s" % os.path.abspath(name))


if __name__ == "__main__":
    main()
