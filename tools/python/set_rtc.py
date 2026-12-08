#!/usr/bin/env python3
"""
set_rtc.py — ساعت DS3231 ربات را با ساعت کامپیوتر تنظیم می‌کند

    python set_rtc.py --port COM5
    python set_rtc.py --port /dev/ttyACM0
"""
import argparse
import datetime
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("pip install pyserial")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    a = ap.parse_args()
    with serial.Serial(a.port, a.baud, timeout=1) as s:
        time.sleep(1.0)
        s.reset_input_buffer()
        now = datetime.datetime.now() + datetime.timedelta(milliseconds=150)  # transmit latency
        cmd = now.strftime("T=%Y-%m-%d %H:%M:%S\n")
        s.write(cmd.encode())
        print("sent:", cmd.strip())
        t_end = time.time() + 2
        while time.time() < t_end:
            line = s.readline().decode(errors="ignore").strip()
            if line:
                print("robot:", line)
                if line.startswith("time set"):
                    break


if __name__ == "__main__":
    main()
