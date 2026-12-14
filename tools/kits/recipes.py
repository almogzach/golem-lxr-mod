"""Sound recipes for the Golem 2 organic kits.

Every recipe takes musical values (Hz, seconds, ratios) and returns kit
parameters. The mappings below were measured with tools/golem-render:

* amp decay: value -> time until the hit has fallen by 40 dB
* filter cutoff: value -> Hz (from valueShaperF2F + SVF_directSetFilterValue)
* transient pitch: value -> playback ratio (MidiParser: 1 + v/33.9 - 0.75)

Nothing here uses drive, distortion or bit reduction: all of it stays clean.
"""
import math

import numpy as np

# measured: amp decay value -> seconds to -40 dB (slope 10..60)
_DECAY_V = [2, 5, 8, 10, 12, 16, 20, 30, 40, 50, 60, 70, 80, 90, 100]
_DECAY_T = [0.025, 0.055, 0.09, 0.125, 0.135, 0.19, 0.26, 0.44, 0.65, 0.93, 1.28, 1.76, 2.43, 3.46, 5.27]

# oscillator waveforms
SINE, TRI, SAW, REC, NOISE = 0, 1, 2, 3, 4
# filter types (kit value)
LP, HP, BP, UBP, NOTCH, PEAK, LP2 = 0, 1, 2, 3, 4, 5, 6
# transients
T_SNAP, T_OFS, T_CLK, T_CK2, T_TIK, T_KIK, T_RIM, T_DRP, T_HAT, T_CLP, T_KK2, T_SNR, T_TOM, T_SP2 = range(14)


def decay(seconds):
    return int(round(np.interp(seconds, _DECAY_T, _DECAY_V)))


def cutoff(hz):
    k = 2 * -0.9 / (1.0001 + 0.9)
    y = min(hz / (0.45 * 44100), 0.999)
    return max(0, min(127, int(round(127 * y / (1 + k - k * y)))))


def note(hz):
    """MIDI note number and fine value (63 = centre) for a frequency."""
    n = 69 + 12 * math.log2(hz / 440.0)
    base = int(round(n))
    frac = n - base  # -0.5..0.5 semitone
    fine = int(round(63.5 + frac * 127))
    return max(0, min(127, base)), max(0, min(127, fine))


def tpitch(ratio):
    return max(0, min(127, int(round((ratio - 0.25) * 33.9))))


def pan(x):
    """x: -1 (left) .. 1 (right)"""
    return int(round(63 + x * 63))


# ---------------------------------------------------------------------------
# voices 1-3 (drum voices)

def drum(v, *, hz, wave=SINE, decay_s=0.4, slope=30, attack=0,
         sweep=0, sweep_time=20, sweep_slope=20,
         mod_hz=None, mod_wave=SINE, mod_amt=0, mix=False,
         click=T_KIK, click_vol=0, click_pitch=1.0,
         ftype=LP, fhz=18000, reso=0, vol=100, pan_x=0.0):
    c, f = note(hz)
    p = {
        f"PAR_OSC_WAVE_DRUM{v}": wave,
        f"PAR_COARSE{v}": c, f"PAR_FINE{v}": f,
        f"PAR_VELOA{v}": attack, f"PAR_VELOD{v}": decay(decay_s), f"PAR_VOL_SLOPE{v}": slope,
        f"PAR_MODAMNT{v}": sweep, f"PAR_MOD_EG{v}": sweep_time, f"PAR_PITCH_SLOPE{v}": sweep_slope,
        f"PAR_MOD_WAVE_DRUM{v}": mod_wave, f"PAR_FMAMNT{v}": mod_amt,
        f"PAR_MIX_MOD_{v}": 1 if mix else 0,
        f"PAR_TRANS{v}_WAVE": click, f"PAR_TRANS{v}_VOL": click_vol, f"PAR_TRANS{v}_FREQ": tpitch(click_pitch),
        f"PAR_FILTER_TYPE_{v}": ftype, f"PAR_FILTER_FREQ_{v}": cutoff(fhz), f"PAR_RESO_{v}": reso,
        f"PAR_VOL{v}": vol, f"PAR_PAN{v}": pan(pan_x),
    }
    mc, _ = note(mod_hz if mod_hz else hz)
    p[f"PAR_FM_FREQ{v}"] = mc
    return p


def kick(v=1, *, hz=50, decay_s=0.45, sweep=34, sweep_time=26, click=T_KIK, click_vol=45,
         click_pitch=1.0, lp=9000, **kw):
    """Acoustic style kick: sine body, short pitch drop, beater click, gentle low pass."""
    return drum(v, hz=hz, decay_s=decay_s, slope=40, sweep=sweep, sweep_time=sweep_time,
                click=click, click_vol=click_vol, click_pitch=click_pitch, ftype=LP, fhz=lp, **kw)


def tom(v, *, hz=110, decay_s=0.5, sweep=16, sweep_time=40, click_vol=35, **kw):
    """Tom / conga: sine with a small pitch drop and a stick transient."""
    kw.setdefault("click", T_TOM)
    return drum(v, hz=hz, decay_s=decay_s, slope=35, sweep=sweep, sweep_time=sweep_time,
                click_vol=click_vol, fhz=kw.pop("fhz", 9000), **kw)


def snare2(v, *, hz=240, decay_s=0.22, noise=0.8, hp=180, click=T_SNR, click_vol=60,
           click_pitch=1.15, sweep=14, **kw):
    """Second snare on a drum voice: tone + noise (mix mode), high passed."""
    return drum(v, hz=hz, decay_s=decay_s, slope=25, sweep=sweep, sweep_time=12,
                mod_wave=NOISE, mod_amt=int(noise * 127), mix=True,
                click=click, click_vol=click_vol, click_pitch=click_pitch,
                ftype=HP, fhz=hp, **kw)


def bell(v, *, hz=800, ratio=1.414, index=0.35, decay_s=1.2, click_vol=15, **kw):
    """Clean FM bell: sine carrier, sine modulator at a non integer ratio."""
    return drum(v, hz=hz, decay_s=decay_s, slope=30, mod_hz=hz * ratio, mod_wave=SINE,
                mod_amt=int(index * 127), mix=False, click=T_TIK, click_vol=click_vol,
                ftype=LP, fhz=kw.pop("fhz", 12000), **kw)


def rim(v, *, hz=520, decay_s=0.06, click_vol=80, **kw):
    """Rim click / side stick."""
    return drum(v, hz=hz, wave=TRI, decay_s=decay_s, slope=20, sweep=8, sweep_time=6,
                click=T_RIM, click_vol=click_vol, ftype=HP, fhz=kw.pop("fhz", 300), **kw)


# ---------------------------------------------------------------------------
# voice 4 (snare: tone + filtered noise)

def snare(*, hz=190, decay_s=0.28, noise=0.75, ftype=UBP, fhz=3500, reso=0, sweep=18,
          sweep_time=14, click=T_SNR, click_vol=55, click_pitch=1.0, noise_rate=1.0,
          repeat=0, attack=0, vol=100, pan_x=0.0, wave=SINE):
    c, f = note(hz)
    return {
        "PAR_OSC_WAVE_SNARE": wave, "PAR_COARSE4": c, "PAR_FINE4": f,
        "PAR_NOISE_FREQ1": int(noise_rate * 127), "PAR_MIX1": int(noise * 127),
        "PAR_MOD_EG4": sweep_time, "PAR_MODAMNT4": sweep, "PAR_PITCH_SLOPE4": 20,
        "PAR_VELOA4": attack, "PAR_VELOD4": decay(decay_s), "PAR_VOL_SLOPE4": 30,
        "PAR_REPEAT4": repeat,
        "PAR_FILTER_TYPE_4": ftype, "PAR_FILTER_FREQ_4": cutoff(fhz), "PAR_RESO_4": reso,
        "PAR_TRANS4_WAVE": click, "PAR_TRANS4_VOL": click_vol, "PAR_TRANS4_FREQ": tpitch(click_pitch),
        "PAR_VOL4": vol, "PAR_PAN4": pan(pan_x),
    }


def clap(*, fhz=1150, decay_s=0.3, bursts=3, gap=12, vol=100, pan_x=0.0, reso=90):
    """Hand clap: band passed noise with re-triggered bursts (snare repeat)."""
    return snare(hz=1000, noise=1.0, ftype=BP, fhz=fhz, reso=reso, sweep=0, click=T_CLP,
                 click_vol=30, decay_s=decay_s, repeat=bursts, attack=gap, vol=vol, pan_x=pan_x)


# ---------------------------------------------------------------------------
# voice 5 (cymbal) and hats 6/7: 3 operator FM metal

def _metal(prefix, *, hz, m1_hz, m2_hz, g1, g2, w1=REC, w2=NOISE, w3=REC):
    c, f = note(hz)
    return c, f, note(m1_hz)[0], note(m2_hz)[0], int(g1 * 127), int(g2 * 127), w1, w2, w3


def cymbal(*, kind="crash", hz=None, decay_s=None, fhz=None, ftype=None, reso=6,
           click_vol=None, vol=100, pan_x=0.3):
    """Crash, ride or china-free splash. No distortion, high passed metal + noise."""
    presets = {
        #        carrier  mod1    mod2   g1    g2   decay  filter        transient
        "crash": (1480,  2093,  3136,  0.55, 0.85, 2.2,  (UBP, 6500), 15),
        "ride":  (2349,  3322,  5274,  0.35, 0.40, 1.7,  (BP, 5200),  40),
        "splash": (1760, 2490,  3951,  0.55, 0.80, 0.9,  (UBP, 7500), 15),
    }
    car, m1, m2, g1, g2, dec, (ft, fc), cv = presets[kind]
    car = hz or car
    c, f, n1, n2, a1, a2, w1, w2, w3 = _metal("", hz=car, m1_hz=m1 * car / presets[kind][0],
                                               m2_hz=m2 * car / presets[kind][0], g1=g1, g2=g2,
                                               w2=NOISE if kind != "ride" else SINE)
    return {
        "PAR_WAVE1_CYM": w1, "PAR_COARSE5": c, "PAR_FINE5": f,
        "PAR_WAVE2_CYM": w2, "PAR_WAVE3_CYM": w3,
        "PAR_MOD_OSC_F1_CYM": n1, "PAR_MOD_OSC_F2_CYM": n2,
        "PAR_MOD_OSC_GAIN1_CYM": a1, "PAR_MOD_OSC_GAIN2_CYM": a2,
        "PAR_VELOA5": 0, "PAR_VELOD5": decay(decay_s or dec), "PAR_VOL_SLOPE5": 22, "PAR_REPEAT5": 0,
        "PAR_FILTER_TYPE_5": ftype if ftype is not None else ft,
        "PAR_FILTER_FREQ_5": cutoff(fhz or fc), "PAR_RESO_5": reso,
        "PAR_TRANS5_WAVE": T_TIK, "PAR_TRANS5_VOL": cv if click_vol is None else click_vol,
        "PAR_TRANS5_FREQ": tpitch(1.0),
        "PAR_VOL5": vol, "PAR_PAN5": pan(pan_x),
    }


def hats(*, hz=3136, g1=0.47, g2=0.70, closed_s=0.11, open_s=0.75,
         fc=9000, ftype=UBP, reso=0, click_vol=20, closed_vol=100, open_vol=100, pan_x=-0.25,
         choke=True, open_fc=None, vel_pitch=22):
    """Closed hat (voice 6) and open hat (voice 7) built from the same metal.

    Square carrier with a noise and a square modulator at 1.414 and 2.12 times
    the carrier, through a unity gain band pass around 9 kHz: most energy sits
    between 5 and 15 kHz like a real pair of hats, without the thin fizz of a
    plain high pass. The open hat's filter is a bit lower so it sounds fuller."""
    c, f, n1, n2, a1, a2, w1, w2, w3 = _metal("", hz=hz, m1_hz=hz * 1.414, m2_hz=hz * 2.12, g1=g1, g2=g2)
    p = {
        "PAR_WAVE1_HH": w1, "PAR_COARSE6": c, "PAR_FINE6": f,
        "PAR_WAVE2_HH": w2, "PAR_WAVE3_HH": w3,
        "PAR_MOD_OSC_F1": n1, "PAR_MOD_OSC_F2": n2,
        "PAR_MOD_OSC_GAIN1": a1, "PAR_MOD_OSC_GAIN2": a2,
        "PAR_VELOA6": 0, "PAR_VELOD6_CLOSED": decay(closed_s), "PAR_VELOD6_OPEN": decay(open_s),
        "PAR_VOL_SLOPE6": 18,
        "PAR_FILTER_TYPE_6": ftype, "PAR_FILTER_FREQ_6": cutoff(fc), "PAR_RESO_6": reso,
        "PAR_TRANS6_WAVE": T_HAT, "PAR_TRANS6_VOL": click_vol, "PAR_TRANS6_FREQ": tpitch(1.0),
        "PAR_VOL6": closed_vol, "PAR_PAN6": pan(pan_x),
        # open hat (voice 7)
        "PAR_HH7_WAVE1": w1, "PAR_HH7_COARSE": c, "PAR_HH7_FINE": f,
        "PAR_HH7_WAVE2": w2, "PAR_HH7_WAVE3": w3,
        "PAR_HH7_MOD_OSC_F1": n1, "PAR_HH7_MOD_OSC_F2": n2,
        "PAR_HH7_MOD_OSC_GAIN1": a1, "PAR_HH7_MOD_OSC_GAIN2": a2,
        "PAR_HH7_ATTACK": 0, "PAR_HH7_DECAY": decay(open_s), "PAR_HH7_SLOPE": 18,
        "PAR_HH7_FILTER_TYPE": ftype, "PAR_HH7_FILTER_FREQ": cutoff(open_fc or fc * 0.88),
        "PAR_HH7_RESO": reso,
        "PAR_HH7_TRANS_WAVE": T_HAT, "PAR_HH7_TRANS_VOL": click_vol, "PAR_HH7_TRANS_FREQ": tpitch(0.9),
        "PAR_HH7_VOL": open_vol, "PAR_HH7_PAN": pan(pan_x),
        "PAR_HH7_CHOKE": 1 if choke else 0,
        # soft hits a little lower, like a real hat (about 2 semitones at the softest)
        "PAR_HH6_VEL_PITCH": vel_pitch, "PAR_HH7_VEL_PITCH": vel_pitch,
    }
    return p
