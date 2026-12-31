#!/usr/bin/env python3
"""Test the user sample loader: folders per voice, copy to flash, reuse, RAM overflow,
changed files and an interrupted copy. Needs `make` in this folder first."""
import os
import struct
import subprocess
import sys
import tempfile
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SDTEST = os.path.join(HERE, "sdtest")
FS = 44140  # REAL_FS of the engine, see Soundengine/config.h


def wav(path, data, rate, bits=16):
    """data: float array (frames,) or (frames, channels) in -1..1"""
    data = np.asarray(data, dtype=np.float64)
    if data.ndim == 1:
        data = data[:, None]
    ch = data.shape[1]
    if bits == 16:
        raw = np.round(data * 32767).astype("<i2").tobytes()
    elif bits == 24:
        v = np.round(data * 8388607).astype("<i4")
        b = v.astype("<u4").view(np.uint8).reshape(-1, 4)[:, :3]
        raw = b.tobytes()
    fmt = struct.pack("<HHIIHH", 1, ch, rate, rate * ch * bits // 8, ch * bits // 8, bits)
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(raw)) + raw
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(b"RIFF" + struct.pack("<I", len(body)) + body)


def expected(data, bits=16):
    """int16 mono frames the loader should produce"""
    data = np.asarray(data, dtype=np.float64)
    if data.ndim == 1:
        data = data[:, None]
    if bits == 16:
        v = np.round(data * 32767).astype(np.int64)
    else:
        v = np.round(data * 8388607).astype(np.int64) >> 8
    s = v.sum(1)
    out = np.trunc(s / data.shape[1]).astype(np.int64)  # C integer division
    return np.clip(out, -32768, 32767)


def checksum(frames):
    h = 0
    for x in frames.astype(np.int64):
        h = (h * 31 + (int(x) & 0xFFFF)) & 0xFFFFFFFFFFFFFFFF
    return h


def run(sd, flash):
    r = subprocess.run([SDTEST, sd, flash], capture_output=True, text=True, check=True)
    lines = r.stdout.strip().split("\n")
    count, erases = int(lines[0].split()[1]), int(lines[0].split()[3])
    samples, voices = {}, {}
    for l in lines[1:]:
        p = l.split()
        if p[0] == "sample":
            samples[p[1]] = dict(owner=int(p[3]), where=p[4], length=int(p[6]), rate=float(p[8]), sum=int(p[10]))
        elif p[0] == "voice":
            voices[int(p[1].rstrip(":"))] = p[2:]
    return count, erases, samples, voices


fails = 0


def check(cond, msg):
    global fails
    print(("ok   " if cond else "FAIL ") + msg)
    if not cond:
        fails += 1


def main():
    rng = np.random.default_rng(1)
    with tempfile.TemporaryDirectory() as td:
        sd = os.path.join(td, "sd")
        flash = os.path.join(td, "flash.bin")
        t = lambda sec, rate: np.arange(int(sec * rate)) / rate
        files = {
            "SAMPLES/1/KICK.WAV": (0.6 * np.sin(2 * np.pi * 50 * t(1.0, 44100)), 44100, 16),
            "SAMPLES/1/KICK2.WAV": (0.5 * np.sin(2 * np.pi * 60 * t(0.5, 44100)), 44100, 16),
            "SAMPLES/4/SNARE.WAV": (0.4 * rng.standard_normal((int(0.4 * 48000), 2)).clip(-2, 2) / 2, 48000, 24),
            "SAMPLES/7/OHAT.WAV": (0.3 * rng.standard_normal(int(2.0 * 44100)).clip(-3, 3) / 3, 44100, 16),
            "SAMPLES/CRASH.WAV": (0.3 * rng.standard_normal(int(2.5 * 44100)).clip(-3, 3) / 3, 44100, 16),
            "SAMPLES/RIDE.WAV": (0.3 * rng.standard_normal(int(2.5 * 44100)).clip(-3, 3) / 3, 44100, 16),
        }
        for name, (d, rate, bits) in files.items():
            wav(os.path.join(sd, name), d, rate, bits)
        os.makedirs(os.path.join(sd, "SAMPLES", "._junk"), exist_ok=True)
        open(os.path.join(sd, "SAMPLES", "._X.WAV"), "wb").write(b"junk")

        # 1. first start: everything is copied into flash where it fits
        count, erases, s, v = run(sd, flash)
        check(count == 6, f"6 samples loaded ({count})")
        check(erases == 1, f"flash erased once on the first start ({erases})")
        for name, (d, rate, bits) in files.items():
            key = os.path.splitext(os.path.basename(name))[0]
            exp = expected(d, bits)
            got = s.get(key, {})
            # a file that fits nowhere completely is cut short: compare what was loaded
            check(key in s and got["length"] <= len(exp) and got["sum"] == checksum(exp[:got["length"]]),
                  f"{key}: content matches ({got.get('where')}, {got.get('length', 0)}/{len(exp)} frames)")
        check(v[1] == ["KICK", "KICK2", "CRASH", "RIDE"], f"voice 1 list: own then shared {v[1]}")
        check(v[4] == ["SNARE", "CRASH", "RIDE"], f"voice 4 list {v[4]}")
        check(v[2] == ["CRASH", "RIDE"], f"voice 2 list: shared only {v[2]}")
        check(abs(s["SNARE"]["rate"] - 48000 / FS) < 1e-3, "48 kHz file keeps its rate")
        where = {k: x["where"] for k, x in s.items()}
        flash_frames = sum(x["length"] for x in s.values() if x["where"] == "flash")
        check(flash_frames <= (512 * 1024 - 4096) // 2, f"flash holds {flash_frames / FS:.2f} s, within 5.9 s")
        # load order: shared files first (CRASH, RIDE), then the voices in turn (KICK, SNARE, OHAT, KICK2)
        check(where["CRASH"] == "flash" and where["RIDE"] == "flash" and where["KICK"] == "ram",
              f"shared files first; a whole file that does not fit in flash goes to RAM ({where})")
        check(where["RIDE"] == "flash" and s["RIDE"]["length"] > 2.0 * FS * 0.9,
              f"a file that fits nowhere whole is cut to the bigger space left ({s['RIDE']['length'] / FS:.2f} s)")
        total = sum(x["length"] for x in s.values())
        check(total > 8.3 * FS, f"flash and RAM are nearly full: {total / FS:.2f} s loaded")
        first = s

        # 2. second start with the same card: no erase, same samples
        count, erases, s, v = run(sd, flash)
        check(erases == 0, f"no flash erase when nothing changed ({erases})")
        check(s == first, "same samples from flash on the second start")

        # 3. a file changes: copied again
        time.sleep(2.1)  # FAT time stamps have a 2 s resolution
        newkick = 0.6 * np.sin(2 * np.pi * 45 * t(1.0, 44100))
        wav(os.path.join(sd, "SAMPLES/1/KICK.WAV"), newkick, 44100)
        count, erases, s, v = run(sd, flash)
        check(erases == 1, f"changed file -> copied again ({erases})")
        check(s["KICK"]["sum"] == checksum(expected(newkick)), "new kick content")

        # 4. copy cut short (power off before the table was written): copied again
        img = bytearray(open(flash, "rb").read())
        img[:4096] = b"\xff" * 4096
        open(flash, "wb").write(img)
        count, erases, s, v = run(sd, flash)
        check(erases == 1 and count == 6, f"interrupted copy -> copied again ({erases})")

        # 5. more than fits anywhere: the last file is cut short, nothing crashes
        wav(os.path.join(sd, "SAMPLES/7/LONG.WAV"), 0.2 * np.sin(2 * np.pi * 300 * t(6.0, 44100)), 44100)
        count, erases, s, v = run(sd, flash)
        total = sum(x["length"] for x in s.values())
        check(total <= (512 * 1024 - 4096) // 2 + 128 * 1024, f"total {total / FS:.2f} s within flash + RAM")
        check("LONG" in s, f"long file loaded (cut) as {s.get('LONG', {}).get('where')} {s.get('LONG', {}).get('length', 0) / FS:.2f} s")

        # 6. empty card: no erase
        empty = os.path.join(td, "empty")
        os.makedirs(empty)
        count, erases, s, v = run(empty, flash)
        check(count == 0 and erases == 0, "no samples -> flash left alone")

    print("all passed" if not fails else f"{fails} FAILED")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
