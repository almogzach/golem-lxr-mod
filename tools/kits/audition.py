"""Render kit voices with the desktop renderer and print simple measurements.

python3 audition.py           -> used as a module by make_kits.py
"""
import os
import subprocess
import tempfile
import wave

import numpy as np

import lxrkit

HERE = os.path.dirname(os.path.abspath(__file__))
RENDER = os.path.join(HERE, "..", "golem-render", "render")
SR = 44100


def render(kit_bytes, score, seconds, extra=()):
    with tempfile.TemporaryDirectory() as td:
        k = os.path.join(td, "k.snd")
        s = os.path.join(td, "s.txt")
        o = os.path.join(td, "o.wav")
        open(k, "wb").write(kit_bytes)
        open(s, "w").write("".join(f"{t:.4f} {v} {vel}\n" for t, v, vel in score))
        subprocess.run([RENDER, k, s, o, "-t", str(seconds), *extra], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        w = wave.open(o)
        d = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2)
    return d


def measure(x):
    """x: mono float array of one hit starting at 0."""
    peak = np.abs(x).max() + 1e-9
    win = int(0.005 * SR)
    n = len(x) // win
    env = np.sqrt((x[:n * win].reshape(n, win) ** 2).mean(1)) + 1e-9
    envdb = 20 * np.log10(env / env.max())
    after = np.where(envdb > -40)[0]
    t40 = (after[-1] + 1) * win / SR if len(after) else 0
    seg = x[int(0.01 * SR):int(0.15 * SR)]
    if len(seg) < 1024:
        seg = x[:4096]
    sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 15))
    f = np.fft.rfftfreq(1 << 15, 1 / SR)
    centroid = (sp * f).sum() / (sp.sum() + 1e-9)
    lowband = (f > 25) & (f < 2000)
    f0 = f[lowband][np.argmax(sp[lowband])]
    return dict(peak_db=20 * np.log10(peak / 32768), clip=bool(peak >= 32700),
                t40=t40, centroid=centroid, f0=f0)


def solo(params, voice, vel=110, seconds=2.5, name="TEST", extra=()):
    kb = lxrkit.build(params, name)
    d = render(kb, [(0.05, voice, vel)], seconds, extra).astype(float)
    x = d[int(0.05 * SR):].sum(1) / 2
    return measure(x), d


def fmt(m):
    return (f"peak {m['peak_db']:6.1f} dB{' CLIP' if m['clip'] else ''}  f0 {m['f0']:7.1f}  "
            f"centroid {m['centroid']:7.0f}  t-40dB {m['t40']:.3f}s")
