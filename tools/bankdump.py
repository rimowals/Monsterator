#!/usr/bin/env python3
"""bankdump - odczyt banku 512 brzmien (.fxb) i ocena kosztu kazdego brzmienia na STM32H7S.

  python tools/bankdump.py bank/FactoryBank1.fxb              # raport
  python tools/bankdump.py bank/FactoryBank1.fxb --csv bank/bank1.csv

Mapa parametrow i poziom pewnosci: docs/PARAMETERS.md. CSV zapisuj w bank/ (poza Gitem).
"""
import argparse
import csv
import os
import struct
import sys
import zlib
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fxbinfo import parse_fxp  # noqa: E402

HEADER, NPAR, NAME = 20, 244, 36
RECORD = NPAR * 4 + NAME

OSC = {"A1": 81, "A2": 93, "B1": 105, "B2": 117}      # poczatek bloku 12 parametrow
FTYPE = {"A": 46, "B": 52}
SWITCH = {"ARP": 217, "CHORUS": 218, "COMP": 219, "DELAY": 220, "DIST": 221, "EQ": 222, "PHASER": 223, "REVERB": 224}
ARP_HOLD, ARP_PITCH, ARP_VEL = 149, 165, 181
POLY, MONO = 139, 80
MODES = ["Up", "Down", "Up/Down", "Up/Down2", "Down/Up", "Down/Up2", "Random", "Ordered", "Step", "Chord"]
VELO = ["Key", "Hold", "Step", "Step + Key", "Step + Hold"]
WAVES = ["Sine", "Saw", "Triangle?", "Pulse", "HPulse?", "QPulse?", "TriSaw?", "Noise"]
LFOW = ["Sine", "Saw", "Ramp", "Triangle", "Pulse", "Half Pulse", "Quarter Pulse", "TriSaw", "Lorenz", "S&H", "Random"]
SRC = ["-", "Velocity", "Mod Wheel", "KeyTrack", "Amp Env A", "Amp Env B", "Mod Env 1", "Mod Env 2", "LFO 1", "LFO 2", "Aftertouch", "Step Velocity"]
DST = ["-", "Volume A", "Volume B", "Volume AB", "Pitch A", "Pitch B", "Pitch AB", "Phase A", "Phase B", "Phase AB", "Pan A", "Pan B", "Pan AB",
       "Cutoff A", "Cutoff B", "Cutoff AB", "Reso A", "Reso B", "Reso AB", "Phaser Freq", "Mix A", "Mix B", "Mix AB",
       "LFO1 Rate", "LFO1 Gain", "LFO2 Rate", "LFO2 Gain", "Dist Amount"]
DIST = ["OverDrive", "FoldBack", "Clip", "Decimate", "BitCrush"]
FXP = {  # pokretla 0-10: nazwa -> parametry
    "DIST": {"amount": 35, "wet": 36}, "PHASER": {"center": 129, "spread": 135, "lr": 134, "width": 136, "rate": 133, "gain": 132, "fb": 131, "wet": 130},
    "CHORUS": {"delay": 14, "rate": 19, "depth": 15, "fb": 17, "width": 20, "wet": 16}, "EQ": {"bass": 38, "bfreq": 39, "treble": 40, "tfreq": 41},
    "DELAY": {"L": 32, "R": 33, "lowcut": 28, "highcut": 27, "smear": 30, "spread": 31, "fb": 26, "width": 34, "wet": 25},
    "REVERB": {"predelay": 144, "damp": 142, "size": 145, "width": 146, "wet": 143}, "COMP": {"ratio": 22, "thresh": 24, "attack": 21, "release": 23}}
AMOUNT = [197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 208, 209, 211, 212, 214, 215]   # cel i-tej ilosci: 225 + i
FILTERS = ["bypass", "LP", "BP?", "HP?"]

# Cykle na probke stereo: glos i filtr z analizy statycznej kodu dla Cortex-M7 (llvm-mca, bez opoznien pamieci),
# nuta (obwiednie, VCA) i stala (efekty) to szacunek. DO ZASTAPIENIA POMIAREM: firmware/bench.
CPU_HZ, SR, SAFE = 600e6, 48000, 0.70
CYC_VOICE, CYC_FILTER, CYC_NOTE, CYC_FIXED = 25, 150, 60, 1400


def load(path):
    with open(path, "rb") as fh:
        bank = parse_fxp(fh.read())
    ch = bank.get("chunk", b"")
    if bank["fxID"] != "syl1" or ch[:4] != b"1lys":
        raise SystemExit(f"{path}: nieznany format danych")
    raw = zlib.decompress(ch[8:])
    count, npar = struct.unpack_from("<II", raw, 8)
    if npar != NPAR or len(raw) != HEADER + count * RECORD:
        raise SystemExit(f"{path}: nieoczekiwany uklad (programow {count}, parametrow {npar}, {len(raw)} B)")
    out = []
    for i in range(count):
        o = HEADER + i * RECORD
        name = raw[o + NPAR * 4:o + RECORD].split(b"\0")[0].decode("latin-1").strip()
        out.append((name, struct.unpack_from(f"<{NPAR}f", raw, o)))
    return out


def analyse(p):
    voices = {k: (round(p[b + 9] * 8) if p[b + 10] > 0.001 else 0) for k, b in OSC.items()}
    parts = [x for x in "AB" if voices[x + "1"] + voices[x + "2"] > 0]
    filters = sum(1 for x in "AB" if round(p[FTYPE[x]] * 3) > 0)
    poly = 1 if p[MONO] >= 0.5 else max(1, round(p[POLY] * 16))   # mono legato gra jedna nute
    uni = sum(voices.values())
    note = uni * CYC_VOICE + filters * CYC_FILTER + CYC_NOTE
    room = CPU_HZ / SR * SAFE - CYC_FIXED
    fit = min(16, int(room / note))
    return {"voices": voices, "parts": len(parts), "oscs": sum(v > 0 for v in voices.values()), "unison": uni,
            "filters": filters, "poly": poly, "fit": fit, "ok": fit >= poly,
            "fx": [k for k, i in SWITCH.items() if p[i] >= 0.5 and k != "ARP"], "arp": p[SWITCH["ARP"]] >= 0.5}


def show(nr, name, p):
    """Opis brzmienia w ukladzie panelu, do porownania z oryginalem."""
    x = analyse(p)
    print(f"{nr:03d}: {name}   polifonia {round(p[POLY] * 16)}{' (mono legato)' if p[MONO] >= .5 else ''}, glosy razem {x['unison'] * x['poly']}")
    for k, b in OSC.items():
        print(f"  OSC {k}: {WAVES[round(p[b + 11] * 7)]:9} glosy {round(p[b + 9] * 8)}  okt {round((p[b + 4] - .5) * 6):+d}  nuta {round((p[b + 3] - .5) * 14):+d}"
              f"  vol {p[b + 10] * 10:.2f}  faza {p[b + 6] * 360:.0f}  det {p[b] * 10:.2f}  stereo {p[b + 8] * 10:.2f}  retrig {int(p[b + 7] >= .5)}")
    for k, b, e in (("A", 42, 0), ("B", 48, 4)):
        print(f"  FILTR {k}: {FILTERS[round(p[b + 4] * 3)]} {12 if p[b + 5] >= .5 else 24} dB  wejscie {['wlasne', 'AB', 'drugie'][round(p[b + 2] * 2)]}"
              f"  cut {p[b] * 10:.2f}  reso {p[b + 3] * 10:.2f}  drive {p[b + 1] * 10:.2f}   AMP ADSR " + " ".join(f"{p[e + i] * 10:.2f}" for i in (0, 1, 3, 2)))
    print(f"  ARP {'ON ' if x['arp'] else 'off'} {MODES[round(p[9] * 9)]}, velo {VELO[round(p[12] * 4)]}, okt {round(p[10] * 3) + 1}, wrap {round(p[13] * 16) or '-'}, time {p[11] * 10:.2f}, gate {p[8] * 10:.2f}")
    print("    hold     ", " ".join("  ->" if v >= .5 else "   ." for v in p[ARP_HOLD:ARP_HOLD + 16]))
    print("    transpose", " ".join(f"{round((v - .5) * 48):+4d}" for v in p[ARP_PITCH:ARP_PITCH + 16]))
    print("    velocity ", " ".join(f"{round(v * 127):4d}" for v in p[ARP_VEL:ARP_VEL + 16]))
    for k, b in ((1, 58), (2, 63)):
        print(f"  LFO {k}: {LFOW[round(p[b + 4] * 10)]}, rate {p[b + 3] * 10:.2f}, gain {p[b + 1] * 10:.2f}, offset {(p[b + 2] - .5) * 20:+.2f}, free {int(p[b] >= .5)}"
              f"   MOD ENV {k}: " + " ".join(f"{p[(71 if k == 1 else 75) + i] * 10:.2f}" for i in (0, 1, 3, 2)))
    src = ["Mod Env 1"] * 2 + ["Mod Env 2"] * 2 + ["LFO 1"] * 2 + ["LFO 2"] * 2 + [SRC[round(p[q] * 11)] for q in (207, 207, 210, 210, 213, 213, 216, 216)]
    for i, q in enumerate(AMOUNT):
        d = round(p[225 + i] * 32)
        if d and src[i] != "-":
            print(f"  MOD: {src[i]:13} -> {DST[d]:12} {(p[q] - .5) * 20:+.2f}")
    for f in x["fx"]:
        extra = f" typ {DIST[round(p[37] * 4)]}" if f == "DIST" else f" pingpong {int(p[29] >= .5)}" if f == "DELAY" else f" dual {int(p[18] >= .5)}" if f == "CHORUS" else ""
        print(f"  {f}:{extra} " + " ".join(f"{n} {p[q] * 10:.2f}" for n, q in FXP[f].items()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("bank")
    ap.add_argument("--csv", help="zapis wszystkich 244 parametrow i analizy")
    ap.add_argument("--show", type=int, nargs="+", metavar="NR", help="opis brzmien o numerach 1-512, jak na panelu")
    a = ap.parse_args()
    pr = load(a.bank)
    if a.show:
        for k in a.show:
            show(k, *pr[k - 1])
        return
    an = [analyse(p) for _, p in pr]
    n = len(pr)
    pct = lambda k: f"{k:4d}  ({100 * k / n:.0f}%)"
    uni = sorted(x["unison"] for x in an)
    print(f"{a.bank}: {n} brzmien, {NPAR} parametry")
    print("oscylatory  :", dict(sorted(Counter(x["oscs"] for x in an).items())))
    print("glosy na nute: mediana", uni[n // 2], " 90%:", uni[int(n * .9)], " max:", uni[-1])
    print("filtry      :", dict(sorted(Counter(x["filters"] for x in an).items())))
    print("polifonia   :", dict(sorted(Counter(x["poly"] for x in an).items())))
    print("arpeggiator :", pct(sum(x["arp"] for x in an)))
    print("efekty      :", dict(Counter(f for x in an for f in x["fx"]).most_common()))
    print("pelna polifonia presetu miesci sie:", pct(sum(x["ok"] for x in an)))
    bad = sorted(((x["fit"] / x["poly"], i) for i, x in enumerate(an) if not x["ok"]))
    print("najtrudniejsze (nr, nazwa, glosy/nute, polifonia -> miesci sie):")
    for _, i in bad[:10]:
        print(f"  {i + 1:3d} {pr[i][0][:28]:28} {an[i]['unison']:2d}  {an[i]['poly']:2d} -> {an[i]['fit']}")
    if a.csv:
        with open(a.csv, "w", newline="", encoding="utf-8") as fh:
            w = csv.writer(fh)
            w.writerow(["nr", "nazwa", "osc", "glosy", "filtry", "polifonia", "miesci", "arp", "fx"] + [f"p{i}" for i in range(NPAR)])
            for i, ((name, p), x) in enumerate(zip(pr, an)):
                w.writerow([i + 1, name, x["oscs"], x["unison"], x["filters"], x["poly"], x["fit"], int(x["arp"]), "+".join(x["fx"])] + [f"{v:.6g}" for v in p])


if __name__ == "__main__":
    main()
