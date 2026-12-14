"""Helpers to write LXR (Golem 2) kit files.

A kit file (NN-NAME.snd) is the 8 character kit name followed by one byte per
sound parameter (END_OF_SOUND_PARAMETERS bytes). The parameter numbers come
straight from Core/Inc/Parameters.h, so this stays in sync with the firmware.
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
PARAMS_H = os.path.join(HERE, "..", "..", "Core", "Inc", "Parameters.h")


def _parse_params(path=PARAMS_H):
    src = open(path).read()
    body = src[src.index("enum ParamEnums"):]
    body = body[body.index("{") + 1:body.index("};")]
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    body = re.sub(r"//[^\n]*", "", body)
    body = re.sub(r"^\s*#.*$", "", body, flags=re.M)
    params, value = {}, 0
    for item in body.split(","):
        item = item.strip()
        if not item:
            continue
        if "=" in item:
            name, expr = [x.strip() for x in item.split("=", 1)]
            value = eval(expr, {}, dict(params))
        else:
            name = item
        params[name] = value
        value += 1
    return params


P = _parse_params()
END = P["END_OF_SOUND_PARAMETERS"]
GOLEM_KIT_MARKER = 0x48  # GolemParams.h

# Clean starting point: no drive, no distortion, no bit crush, no LFOs, no
# CV routings, velocity controls volume. Every kit starts from this.
BASE = {}


def _base():
    b = {}
    for v in range(1, 4):
        b[f"PAR_DRIVE{v}"] = 0
    b["PAR_SNARE_DISTORTION"] = 0
    b["PAR_CYMBAL_DISTORTION"] = 0
    b["PAR_HAT_DISTORTION"] = 0
    b["PAR_HH7_DISTORTION"] = 0
    for v in range(1, 7):
        b[f"PAR_VOICE_DECIMATION{v}"] = 127
        b[f"PAR_FILTER_DRIVE_{v}"] = 0
        b[f"PAR_VOLUME_MOD_ON_OFF{v}"] = 1
        b[f"PAR_PWM_{v}"] = 0
        b[f"PAR_AMOUNT_LFO{v}"] = 0
    b["PAR_VOICE_DECIMATION_ALL"] = 127
    b["PAR_HH7_DECIMATION"] = 127
    b["PAR_HH7_VOLUME_MOD"] = 1
    b["PAR_HH7_VALID"] = GOLEM_KIT_MARKER
    b["PAR_HH7_CHOKE"] = 1
    for n in ("FINE1", "FINE2", "FINE3", "FINE4", "FINE5", "FINE6", "HH7_FINE"):
        b["PAR_" + n] = 63
    for v in range(1, 7):
        b[f"PAR_PAN{v}"] = 63
        b[f"PAR_FILTER_TYPE_{v}"] = 0
    b["PAR_HH7_PAN"] = 63
    # FX rack ready for the per voice sends: a warm delay. All sends start at 0,
    # so the kit sounds dry until a send is turned up on the mix page.
    b["PAR_FX_TYPE"] = 4          # delay
    b["PAR_FX_DRY_WET"] = 40      # = send return level
    b["PAR_FX_P1"] = 70           # time
    b["PAR_FX_P2"] = 100          # range
    b["PAR_FX_P3"] = 75           # tone (darker repeats)
    b["PAR_FX_P4"] = 45           # feedback
    for v in range(1, 8):
        b[f"PAR_FX_SEND{v}"] = 0
        b[f"PAR_SMP_START{v}"] = 0      # whole sample
        b[f"PAR_SMP_LEN{v}"] = 127
    b["PAR_HH6_VEL_PITCH"] = 0
    b["PAR_HH7_VEL_PITCH"] = 0
    return b


BASE = _base()


INIT_KIT_C = os.path.join(HERE, "..", "..", "Core", "Src", "Preset", "initKit.c")


def init_kit():
    """The firmware's own init kit (without its 8 byte name)."""
    src = open(INIT_KIT_C).read()
    src = src[src.index("{", src.index("initKit[")) + 1:]
    src = src[:src.index("}")]
    vals = [int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", src)]
    return bytearray((vals[8:] + [0] * END)[:END])


def build(params, name):
    """params: dict PAR_NAME -> value (0..255). Returns the kit file bytes."""
    data = init_kit()
    for k, v in {**BASE, **params}.items():
        if k not in P:
            raise KeyError(k)
        idx = P[k]
        if idx >= END:
            raise ValueError(f"{k} is not a sound parameter")
        if not 0 <= int(v) <= 255:
            raise ValueError(f"{k}={v}")
        data[idx] = int(v)
    nm = name.upper()[:8].ljust(8).encode("ascii")
    return nm + bytes(data)


def file_name(slot, name):
    """Same scheme as the firmware: NN-NAME.snd with the first 5 name characters."""
    short = "".join(c if c.isalnum() else "_" for c in name.upper()[:5]).rstrip("_")
    return f"{slot:02d}-{short}.snd"
