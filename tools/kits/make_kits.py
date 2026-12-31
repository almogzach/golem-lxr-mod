#!/usr/bin/env python3
"""Build the Golem 2 organic kits.

    python3 tools/kits/make_kits.py [--out DIR] [--previews DIR]

Writes an LXR project folder (prj.nfo + NN-NAME.snd) that can be copied to the
SD card as /projNN. With --previews it also renders a short groove for every kit
with the desktop renderer (tools/golem-render, build it with make first).

Voice layout in every kit:
  1 kick        2 tom / bell / perc      3 second snare (higher) or rim
  4 snare or clap                        5 crash or ride
  6 closed hat  7 open hat (choked by the closed hat)
"""
import argparse
import os
import random

import numpy as np

import lxrkit
import recipes as r

# loudness targets: max 10 ms RMS of a hit at velocity 110, dBFS
TARGET = {
    "kick": -17.5, "snare": -19.5, "clap": -24.0, "snare2": -25.0, "rim": -24.0,
    "tom": -21.0, "conga": -22.0, "bell": -26.0, "crash": -27.5, "ride": -27.5,
    "ch": -27.0, "oh": -28.0,
}


def kit_studio():
    """Studio acoustic kit: round kick, floor tom, high snare, big snare, crash."""
    return "STUDIO", {
        1: ("kick", r.kick(hz=52, decay_s=0.42, sweep=32, sweep_time=26, click=r.T_KIK, click_vol=50, lp=7000)),
        2: ("tom", r.tom(2, hz=98, decay_s=0.75, sweep=14, sweep_time=45, pan_x=0.35)),
        3: ("snare2", r.snare2(3, hz=330, decay_s=0.18, noise=0.8, hp=250, click_vol=70, click_pitch=1.3, pan_x=-0.1)),
        4: ("snare", r.snare(hz=185, decay_s=0.32, noise=0.72, ftype=r.UBP, fhz=3500, click=r.T_SNR, click_vol=60)),
        5: ("crash", r.cymbal(kind="crash", pan_x=0.45)),
        6: ("hats", r.hats(hz=3136, closed_s=0.10, open_s=0.85, fc=8800, pan_x=-0.35)),
    }


def kit_jazz():
    """Small jazz kit: tuned up felt kick, ride with bell, brushy snare, tight high snare."""
    return "JAZZ", {
        1: ("kick", r.kick(hz=62, decay_s=0.36, sweep=22, sweep_time=22, click=r.T_KIK, click_vol=30, lp=4500)),
        2: ("bell", r.bell(2, hz=1568, ratio=2.76, index=0.18, decay_s=1.6, click_vol=25, pan_x=0.4)),
        3: ("snare2", r.snare2(3, hz=370, decay_s=0.18, noise=0.8, hp=200, click_vol=70, click_pitch=1.45, pan_x=-0.1)),
        4: ("snare", r.snare(hz=210, decay_s=0.45, noise=0.85, ftype=r.UBP, fhz=3200, sweep=10,
                             click=r.T_SNAP, click_vol=20, click_pitch=1.2)),
        5: ("ride", r.cymbal(kind="ride", decay_s=2.4, pan_x=0.4)),
        6: ("hats", r.hats(hz=2794, closed_s=0.08, open_s=0.6, fc=8000, click_vol=35, pan_x=-0.35)),
    }


def kit_house():
    """Organic house: warm round kick, wood perc bell, rim snare, real sounding clap."""
    return "HOUSE", {
        1: ("kick", r.kick(hz=49, decay_s=0.55, sweep=40, sweep_time=24, click=r.T_KK2, click_vol=35, lp=5500)),
        2: ("bell", r.bell(2, hz=830, ratio=1.48, index=0.28, decay_s=0.35, click_vol=20, pan_x=0.35)),
        3: ("snare2", r.snare2(3, hz=290, decay_s=0.18, noise=0.8, hp=200, click_vol=75, click_pitch=1.2, pan_x=0.15)),
        4: ("clap", r.clap(fhz=1150, decay_s=0.32, bursts=3, gap=12)),
        5: ("ride", r.cymbal(kind="ride", decay_s=1.4, pan_x=0.35)),
        6: ("hats", r.hats(hz=3322, closed_s=0.07, open_s=0.42, fc=9500, click_vol=15, pan_x=-0.3)),
    }


def kit_dnb():
    """Drum and bass: tight punchy kick, cracking snare, ghost snare, ride, short hats."""
    return "DNB", {
        1: ("kick", r.kick(hz=56, decay_s=0.30, sweep=38, sweep_time=20, click=r.T_KIK, click_vol=65, click_pitch=1.15, lp=9000)),
        2: ("bell", r.bell(2, hz=2093, ratio=2.76, index=0.15, decay_s=0.9, click_vol=30, pan_x=0.4)),
        3: ("snare2", r.snare2(3, hz=410, decay_s=0.15, noise=0.8, hp=250, click_vol=75, click_pitch=1.5, pan_x=-0.15)),
        4: ("snare", r.snare(hz=200, decay_s=0.26, noise=0.7, ftype=r.UBP, fhz=4500, click=r.T_SNR, click_vol=75,
                             click_pitch=1.1, sweep=24, sweep_time=10)),
        5: ("ride", r.cymbal(kind="ride", decay_s=1.6, pan_x=0.4)),
        6: ("hats", r.hats(hz=3520, closed_s=0.06, open_s=0.5, fc=10000, click_vol=25, pan_x=-0.3)),
    }


def kit_boombap():
    """Hip hop / breaks: fat kick, warm snare, side stick, crash."""
    return "BOOMBAP", {
        1: ("kick", r.kick(hz=47, decay_s=0.6, sweep=30, sweep_time=30, click=r.T_KK2, click_vol=45, lp=4000)),
        2: ("tom", r.tom(2, hz=130, decay_s=0.55, sweep=14, pan_x=0.3)),
        3: ("rim", r.rim(3, hz=540, pan_x=-0.1)),
        4: ("snare", r.snare(hz=175, decay_s=0.36, noise=0.68, ftype=r.UBP, fhz=2800,
                             click=r.T_SNR, click_vol=55, click_pitch=0.9)),
        5: ("crash", r.cymbal(kind="crash", decay_s=1.8, fhz=5500, pan_x=0.45)),
        6: ("hats", r.hats(hz=2960, closed_s=0.09, open_s=0.55, fc=8200, click_vol=25, pan_x=-0.3)),
    }


def kit_techno():
    """Organic techno: deep clean kick, wooden bell, snare and clap, ride."""
    return "TECHNO", {
        1: ("kick", r.kick(hz=46, decay_s=0.65, sweep=44, sweep_time=22, click=r.T_KIK, click_vol=30, lp=3500)),
        2: ("bell", r.bell(2, hz=587, ratio=3.5, index=0.22, decay_s=0.5, click_vol=15, pan_x=0.3)),
        3: ("snare2", r.snare2(3, hz=270, decay_s=0.2, noise=0.8, hp=220, click_vol=55, pan_x=-0.1)),
        4: ("clap", r.clap(fhz=1350, decay_s=0.4, bursts=4, gap=10)),
        5: ("ride", r.cymbal(kind="ride", decay_s=1.1, pan_x=0.35)),
        6: ("hats", r.hats(hz=3729, closed_s=0.05, open_s=0.35, fc=10000, click_vol=10, pan_x=-0.25)),
    }


def kit_afro():
    """Afro / latin percussion: low drum, conga, timbale style high snare, snare, splash."""
    return "AFRO", {
        1: ("kick", r.kick(hz=58, decay_s=0.5, sweep=24, sweep_time=30, click=r.T_TOM, click_vol=40, lp=3000)),
        2: ("conga", r.tom(2, hz=196, decay_s=0.35, sweep=10, sweep_time=18, click=r.T_SNAP, click_vol=0, pan_x=0.4)),
        3: ("snare2", r.snare2(3, hz=520, decay_s=0.25, noise=0.45, hp=380, click=r.T_RIM, click_vol=55, pan_x=-0.3)),
        4: ("snare", r.snare(hz=230, decay_s=0.22, noise=0.62, ftype=r.UBP, fhz=4000, click=r.T_SNR, click_vol=50)),
        5: ("crash", r.cymbal(kind="splash", pan_x=0.45)),
        6: ("hats", r.hats(hz=3520, closed_s=0.05, open_s=0.3, fc=9500, click_vol=20, pan_x=-0.35)),
    }


def kit_garage():
    """UK garage / 2-step: punchy round kick, glassy bell, rim, crisp clap."""
    return "GARAGE", {
        1: ("kick", r.kick(hz=53, decay_s=0.38, sweep=36, sweep_time=22, click=r.T_KIK, click_vol=55, lp=6500)),
        2: ("bell", r.bell(2, hz=1319, ratio=1.414, index=0.2, decay_s=0.8, click_vol=10, pan_x=0.35)),
        3: ("rim", r.rim(3, hz=600, pan_x=0.15)),
        4: ("clap", r.clap(fhz=1500, decay_s=0.26, bursts=3, gap=11)),
        5: ("crash", r.cymbal(kind="crash", decay_s=1.6, fhz=7000, pan_x=0.4)),
        6: ("hats", r.hats(hz=3322, closed_s=0.06, open_s=0.4, fc=9800, click_vol=15, pan_x=-0.3)),
    }


KITS = [kit_studio, kit_jazz, kit_house, kit_dnb, kit_boombap, kit_techno, kit_afro, kit_garage]

VOL_KEY = {1: "PAR_VOL1", 2: "PAR_VOL2", 3: "PAR_VOL3", 4: "PAR_VOL4", 5: "PAR_VOL5", 6: "PAR_VOL6", 7: "PAR_HH7_VOL"}


def assemble(voices):
    params, roles = {}, {}
    for v, (role, p) in voices.items():
        params.update(p)
        if role == "hats":
            roles[6], roles[7] = "ch", "oh"
        else:
            roles[v] = role
    return params, roles


def level(params, roles):
    """Set every voice's volume so the kit is balanced (uses the renderer)."""
    import audition
    for v, role in roles.items():
        key = VOL_KEY[v]
        params[key] = 100
        _, d = audition.solo(params, v, vel=110, seconds=1.0 if role not in ("crash", "ride", "oh") else 2.0)
        x = d[int(0.05 * audition.SR):].astype(float).sum(1) / 2
        w = int(0.01 * audition.SR)
        n = len(x) // w
        loud = 20 * np.log10(np.sqrt((x[:n * w].reshape(n, w) ** 2).mean(1)).max() / 32768 + 1e-9)
        vol = 100 * 10 ** ((TARGET[role] - loud) / 20)
        params[key] = int(max(10, min(127, round(vol))))
    return params


# ---------------------------------------------------------------------------
# demo grooves (time in 16th steps, voice, velocity)

def groove(name):
    g = {
        "STUDIO": (100, "1...1.....1.1...|....4.......4..3|6.6.6.6.6.6.6.7.|5...............|..2.........2.2."),
        "JAZZ": (138, "1.........1.....|....3.......4...|6...6...6...6...|5..55..55..55..5|2.........2....."),
        "HOUSE": (122, "1...1...1...1...|....4.......4...|..7...7...7...7.|6.6.6.6.6.6.6.6.|...3......3..3..|..2...2...2..2.2"),
        "DNB": (172, "1.........1.....|....4..3.3..4...|6.6.6.6.6.6.6.6.|5...5...5...5...|.......2.......2"),
        "BOOMBAP": (90, "1......1..1.....|....4.......4..3|6.6.6.6.6.6.6.7.|5...............|...........2...."),
        "TECHNO": (128, "1...1...1...1...|....4.......4...|..7...7...7...7.|66.666.666.666.6|.2..2..2.2..2...|.......3......3."),
        "AFRO": (110, "1.....1...1.....|...3..3....3..3.|6.666.666.666.67|..2..2.2..2..2.2|....4.......4...|5..............."),
        "GARAGE": (132, "1......1..1.....|....4.......4...|..7...7...7...7.|.6.6.6.6.6.6.6.6|...3.....3......|5...........2..."),
    }[name]
    bpm, rows = g
    rnd = random.Random(name)
    score = []
    step = 60.0 / bpm / 4
    for bar in range(2):
        for row in rows.split("|"):
            for i, ch in enumerate(row):
                if ch == ".":
                    continue
                v = int(ch)
                accent = 118 if i % 4 == 0 else (96 if i % 2 == 0 else 84)
                vel = max(40, min(127, accent + rnd.randint(-10, 8)))
                swing = step * 0.12 if (i % 2 == 1 and name in ("HOUSE", "GARAGE", "BOOMBAP", "JAZZ")) else 0
                t = 0.1 + (bar * 16 + i) * step + swing + rnd.uniform(-0.003, 0.003)
                score.append((max(0.0, t), v, vel))
    score.sort()
    return score, 0.1 + 32 * step + 1.5


def preview(kit_bytes, name, path):
    import audition
    import wave
    score, length = groove(name)
    d = audition.render(kit_bytes, score, length)
    w = wave.open(path, "wb")
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(44100)
    w.writeframes(d.astype("<i2").tobytes())
    w.close()
    peak = np.abs(d).max()
    return 20 * np.log10(peak / 32768 + 1e-9)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(lxrkit.HERE, "..", "..", "kits", "proj20"))
    ap.add_argument("--previews")
    ap.add_argument("--no-level", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    open(os.path.join(a.out, "prj.nfo"), "wb").write(b"ORGANIC ")
    if a.previews:
        os.makedirs(a.previews, exist_ok=True)
    for slot, fn in enumerate(KITS):
        name, voices = fn()
        params, roles = assemble(voices)
        if not a.no_level:
            params = level(params, roles)
        kb = lxrkit.build(params, name)
        fname = lxrkit.file_name(slot, name)
        open(os.path.join(a.out, fname), "wb").write(kb)
        msg = f"{fname:16s} vols " + " ".join(f"{v}:{params[VOL_KEY[v]]}" for v in sorted(roles))
        if a.previews:
            pk = preview(kb, name, os.path.join(a.previews, f"{slot:02d}-{name}.wav"))
            msg += f"  preview peak {pk:.1f} dBFS"
        print(msg)


if __name__ == "__main__":
    main()
