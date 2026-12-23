#!/usr/bin/env python3
"""render_reference - probki wzorcowe z Twojej licencjonowanej kopii Sylenth1 (Windows).

Laduje wtyczke jak kazdy program DAW: ustawia pokretla, gra nuty MIDI, zapisuje WAV. Niczego w niej nie zmienia.
Na poczatku sprawdza, czy numery parametrow wtyczki zgadzaja sie z bankiem. Jesli nie, konczy bez renderowania.

  pip install pedalboard numpy
  python tools\\render_reference.py                        (szuka Sylenth1.vst3 w typowym miejscu)
  python tools\\render_reference.py --plugin "C:\\sciezka\\Sylenth1.vst3"

Wynik: bank\\ref\\ (poza Gitem): params.csv, tests.csv i pliki .wav.
"""
import argparse
import csv
import glob
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bankdump  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SR = 48000
LEAD = 0.25     # cisza przed nuta: czas na ustabilizowanie parametrow
NPAR = bankdump.NPAR


def base():
    """Czyste brzmienie: 1 pila, bez filtra, obwiedni, modulacji i efektow."""
    p = [0.0] * NPAR
    for i, v in {3: 1, 7: 1, 8: .5, 11: .5, 47: 0, 60: .5, 65: .5, 54: .5, 68: .5, 69: .5, 70: 0,
                 134: .5, 135: .5, 137: .5, 138: 1 / 23, 139: 4 / 16, 140: 1}.items():
        p[i] = v
    for b in bankdump.OSC.values():
        for o, v in {1: .5, 3: .5, 4: .5, 5: .5, 7: 1, 8: 0, 9: 0, 10: 1, 11: 1 / 7}.items():
            p[b + o] = v
    p[81 + 9] = 1 / 8
    for i in range(165, 181):
        p[i] = .5
    for i in range(181, 197):
        p[i] = 100 / 127
    for i in bankdump.AMOUNT:
        p[i] = .5
    return p


def tests():
    """(nazwa, zmiany parametrow, nuty [(nuta, velocity, start, koniec)], czas)"""
    T = []
    A3 = [(57, 100, 0, 1.0)]
    def add(name, ch, notes=A3, dur=1.5): T.append((name, ch, notes, dur))
    LP24, NOISE = {46: 1 / 3, 47: 0}, {92: 1}

    for w in range(8):
        add(f"wave_{w}", {92: w / 7})
    for v in (.25, .5, .75):
        add(f"vol_{v}", {91: v})
    for v in (.25, .75, 1):
        add(f"main_{v}", {68: v})
        add(f"mixa_{v}", {69: v})
    for n, vel in ((57, 1), (57, 32), (57, 64), (57, 127)):
        add(f"velocity_{vel}", {}, [(n, vel, 0, 1.0)])
    add("phase_0.25", {87: .25}); add("pan_0.25", {86: .25}); add("fine_1", {82: 1})

    long = [(57, 100, 0, 4.0)]
    for v in range(2, 9):
        add(f"unison_v{v}", {90: v / 8, 81: .5, 89: 1}, long, 4.2)
    for d in (.1, .25, .75, 1):
        add(f"detune_{d}", {90: 1, 81: d, 89: 1}, long, 4.2)
    add("stereo_0.5", {90: 1, 81: .5, 89: .5}, long, 4.2)
    add("noretrig", {90: 1, 81: .5, 89: 1, 88: 0}, [(57, 100, 0, 1), (57, 100, 1.2, 2.2)], 2.5)

    for c in range(11):
        add(f"cutoff_{c / 10}", {**NOISE, **LP24, 42: c / 10}, dur=1.3)
    for c in (0, .25, .75, 1):
        add(f"ctlcut_{c}", {**NOISE, **LP24, 42: .5, 54: c}, dur=1.3)
    for r in (.25, .5, .75, .9, 1):
        add(f"reso_{r}", {**NOISE, **LP24, 42: .5, 45: r}, dur=1.3)
        add(f"ctlreso_{r}", {**NOISE, **LP24, 42: .5, 56: r}, dur=1.3)
    for t in (1, 2, 3):
        for s in (0, 1):
            add(f"type_{t}_{'12' if s else '24'}", {**NOISE, 46: t / 3, 47: s, 42: .5, 45: .3}, dur=1.3)
    for d in (0, .25, .5, 1):
        for w in (0, 1):
            add(f"drive_{d}_warm{w}", {**LP24, 42: .6, 43: d, 57: w})
    for n in (33, 57, 81):
        add(f"keytrack_{n}", {**NOISE, **LP24, 42: .5, 55: 1}, [(n, 100, 0, 1.0)], 1.3)

    for v in (.05, .1, .2, .3, .5, .7):
        add(f"attack_{v}", {0: v}, [(69, 100, 0, 7.5)], 8)
        add(f"decay_{v}", {1: v, 3: 0}, [(69, 100, 0, 7.5)], 8)
        add(f"release_{v}", {2: v}, [(69, 100, 0, .5)], 8)
    for v in (.25, .5, .75):
        add(f"sustain_{v}", {1: .1, 3: v})
    for v in (0, .1, .25, .5, .75, 1):                       # LFO 1 -> Pitch A
        add(f"lforate_{v}", {59: 1, 61: v, 201: .6, 229: 4 / 32}, [(69, 100, 0, 7.5)], 8)
    for v in (.55, .75, 1):                                  # Velocity -> Pitch A: skala ilosci modulacji
        add(f"modpitch_{v}", {207: 1 / 11, 205: v, 233: 4 / 32}, [(57, 127, 0, 1.0)])
        add(f"modcut_{v}", {**NOISE, **LP24, 42: .3, 207: 1 / 11, 205: v, 233: 13 / 32}, [(57, 127, 0, 1.0)], 1.3)
    for v in (.25, .5, .75):
        add(f"porta_{v}", {80: 1, 141: v}, [(45, 100, 0, 1.0), (69, 100, .9, 4.0)], 4.2)

    # Arpeggiator: krotkie nuty, pozycje i wysokosci odczytam z nagrania.
    arp = {217: 1, 8: .5, 9: 0, 10: 0, 11: .5, 12: 0, 13: 0}
    def chord(*n, vel=(100, 100, 100)): return [(k, vel[i], 0, 5.0) for i, k in enumerate(n)]
    for m in range(10):
        add(f"arp_mode{m}", {**arp, 9: m / 9}, chord(57, 64, 72), 5.3)
        add(f"arp_mode{m}_oct2", {**arp, 9: m / 9, 10: 1 / 3}, chord(57, 64, 72), 5.3)
    add("arp_ordered_press", {**arp, 9: 7 / 9}, [(72, 100, 0, 5), (57, 100, .02, 5), (64, 100, .04, 5)], 5.3)
    add("arp_wrap4_oct2", {**arp, 10: 1 / 3, 13: 4 / 16}, chord(57, 64, 72), 5.3)
    holds = {149 + i: 1 for i in (1, 4)}
    steps = {165: .75, 166: .5 + 7 / 48, 169: .5 + 5 / 48}
    add("arp_hold_up", {**arp, **holds}, chord(57, 64, 72), 5.3)
    add("arp_hold_step", {**arp, **holds, **steps, 9: 8 / 9}, [(57, 100, 0, 5)], 5.3)
    add("arp_step_chord", {**arp, **steps, 9: 8 / 9}, chord(57, 64, 72), 5.3)
    add("arp_pause", {**arp, 182: 0, 184: 0}, chord(57, 64, 72), 5.3)
    for v in range(5):
        add(f"arp_velo{v}", {**arp, 12: v / 4, 181: 40 / 127, 182: 127 / 127, 183: 80 / 127},
            chord(57, 64, 72, vel=(120, 60, 90)), 5.3)
    for g in (.1, .9, 1):
        add(f"arp_gate{g}", {**arp, 8: g}, chord(57, 64, 72), 5.3)
    for t in (.3, .63, .8):
        add(f"arp_time{t}", {**arp, 11: t}, chord(57, 64, 72), 5.3)
    add("arp_swing", {**arp, 243: .5}, chord(57, 64, 72), 5.3)
    return T


def extra_tests():
    """Druga tura: rzeczy, ktorych pierwsza nie rozstrzygnela, i cale brzmienia z banku 1."""
    T = []
    A3 = [(57, 100, 0, 1.0)]
    LP24, NOISE = {46: 1 / 3, 47: 0}, {92: 1}
    arp = {217: 1, 8: .5, 9: 0, 10: 0, 11: .5, 12: 0, 13: 0}
    vol = {91: 0, 207: 1 / 11, 205: 1, 233: 1 / 32}                    # Velocity -> Volume A
    def add(name, ch, notes=A3, dur=1.5): T.append((name, ch, notes, dur))
    def chord(vel): return [(n, v, 0, 5.0) for n, v in zip((57, 64, 72), vel)]
    for v in range(5):
        add(f"x_velo{v}", {**arp, **vol, 12: v / 4, 181: 40 / 127, 182: 1, 183: 80 / 127}, chord((120, 60, 90)), 5.3)
        add(f"x_velostep{v}", {**arp, **vol, 9: 8 / 9, 12: v / 4, 181: 40 / 127, 182: 1, 183: 0}, [(57, 90, 0, 5)], 5.3)
    add("x_step_order", {**arp, 9: 8 / 9}, [(72, 100, 0, 5), (57, 100, .02, 5), (64, 100, .04, 5)], 5.3)
    add("x_step_wrap", {**arp, 9: 8 / 9, 10: 1 / 3, 13: 4 / 16, 166: .75, 170: .5 + 5 / 48}, A3[:0] + [(57, 100, 0, 5)], 5.3)
    for n in (33, 57, 81):
        add(f"x_keytrack_{n}", {207: 3 / 11, 205: .55, 233: 4 / 32}, [(n, 100, 0, 1.0)])
    for v in (.3, .5):
        add(f"x_modenv_{v}", {207: 6 / 11, 205: .6, 233: 4 / 32, 71: 0, 72: v, 74: 0}, [(57, 100, 0, 2.5)], 3)
        add(f"x_modenvatt_{v}", {207: 6 / 11, 205: .6, 233: 4 / 32, 71: v, 74: 1}, [(57, 100, 0, 2.5)], 3)
        add(f"x_ampmod_{v}", {207: 4 / 11, 205: .6, 233: 4 / 32, 1: v, 3: .3}, [(57, 100, 0, 2.5)], 3)
    add("x_env_filter", {**LP24, 42: .6, 43: .5, 45: .9, 2: .3}, [(45, 100, 0, .5)], 2)
    for w in range(11):
        add(f"x_lfo_{w}", {58: 0, 59: 1, 61: .5, 62: w / 10, 201: .6, 229: 4 / 32}, [(69, 100, 0, 3.8)], 4)
    for v in (0, .5, 1):
        add(f"x_phase_{v}", {92: 1 / 7, 207: 1 / 11, 205: v, 233: 7 / 32}, [(57, 127, 0, 1.0)])
    for d in (.05, .1, .15):
        add(f"x_drive_{d}", {**LP24, 42: .6, 43: d})
    add("x_porta_slide", {80: 1, 140: 0, 141: .6}, [(45, 100, 0, .5), (57, 100, .7, 1.5), (69, 100, 1.4, 2.5)], 3)
    add("x_porta_normal", {80: 1, 140: 1, 141: .6}, [(45, 100, 0, .5), (57, 100, .7, 1.5), (69, 100, 1.4, 2.5)], 3)
    # Efekty pojedynczo. Zrodla: krotkie klikniecie, szum, staly ton.
    CLICK, SINE = [(81, 100, 0, .004)], {92: 0}
    D = {148: 1, 220: 1, 25: .5, 26: .5, 27: 0, 28: 0, 29: 0, 30: 0, 31: .5, 32: 6 / 15, 33: 9 / 15, 34: 1}
    for nm, ch in {"base": {}, "wet25": {25: .25}, "wet75": {25: .75}, "wet100": {25: 1}, "fb0": {26: 0}, "fb80": {26: .8}, "fb100": {26: 1},
                   "pp": {29: 1}, "pp_same": {29: 1, 33: 6 / 15}, "pp_spread0": {29: 1, 31: 0}, "pp_spread1": {29: 1, 31: 1}, "spread0": {31: 0}, "spread1": {31: 1},
                   "smear3": {30: .3}, "smear10": {30: 1}, "high": {27: .3}, "low": {28: .5}, "width0": {34: 0}, "width5": {34: .5},
                   "pan": {86: 0}, "pp_pan": {86: 0, 29: 1}, "free": {148: 0}, "free2": {148: 0, 32: .7, 33: .3}}.items():
        add(f"f_delay_{nm}", {**D, **ch}, CLICK, 4)
    for t in range(5):
        for a in (.1, .25, .5, .75, 1):
            add(f"f_dist_{t}_{a}", {**SINE, 221: 1, 35: a, 36: 1, 37: t / 4}, dur=1.2)
    add("f_dist_wet", {**SINE, 221: 1, 35: .5, 36: .5, 37: .5}, dur=1.2)
    add("f_dist_loud", {**SINE, 68: 1, 221: 1, 35: .25, 36: 1, 37: 0}, dur=1.2)
    H = {148: 1, 223: 1, 129: .5, 130: 1, 131: 0, 132: 0, 133: .3, 134: .5, 135: .5, 136: 1}
    for nm, ch in {"wet100": {}, "wet50": {130: .5}, "wet25": {130: .25}, "c0": {130: .5, 129: 0}, "c25": {130: .5, 129: .25}, "c75": {130: .5, 129: .75}, "c100": {130: .5, 129: 1},
                   "s0": {130: .5, 135: 0}, "s100": {130: .5, 135: 1}, "fb50": {130: .5, 131: .5}, "fb90": {130: .5, 131: .9}, "off": {130: .5, 134: 1}, "w0": {130: .5, 134: 1, 136: 0},
                   "lfo": {130: .5, 132: .5}, "lfo1": {130: .5, 132: 1}}.items():
        add(f"f_phaser_{nm}", {**NOISE, **H, **ch}, [(57, 100, 0, 3.5)], 3.6)
    C = {218: 1, 14: .5, 15: 0, 16: .5, 17: 0, 18: 0, 19: .5, 20: 1}
    for nm, ch in {"base": {}, "dual": {18: 1}, "wet25": {16: .25}, "wet100": {16: 1}, "fb50": {17: .5}, "fb100": {17: 1}, "w0": {20: 0}, "pan": {86: 0}, "d0": {14: 0}, "dual_depth": {18: 1, 15: .5}, "depth": {15: .5}}.items():
        add(f"f_chorus_{nm}", {**C, **ch}, CLICK, 1.5)
    for nm, ch in {"single": {15: 1, 16: 1}, "single5": {15: .5, 16: 1}, "dual": {15: 1, 16: 1, 18: 1}, "slow": {15: 1, 16: 1, 19: .3}}.items():
        add(f"f_chorusmod_{nm}", {**SINE, **C, **ch}, [(81, 100, 0, 3.5)], 3.6)
    for m in (0, 1):
        for f in (.25, .5, .75, 1):
            add(f"f_eq{m}_bass{f}", {**NOISE, 222: 1, 242: m, 38: 1, 39: f, 40: 0, 41: .5}, [(57, 100, 0, 1.9)], 2)
        for f in (0, .25, .5, .75):
            add(f"f_eq{m}_treble{f}", {**NOISE, 222: 1, 242: m, 38: 0, 39: .5, 40: 1, 41: f}, [(57, 100, 0, 1.9)], 2)
    add("f_eq_flat", {**NOISE, 222: 1, 38: 0, 39: .5, 40: 0, 41: .5}, [(57, 100, 0, 1.9)], 2)
    R = {224: 1, 142: .5, 143: .5, 144: 0, 145: .5, 146: 1}
    for nm, ch in {"base": {}, "size0": {145: 0}, "size25": {145: .25}, "size75": {145: .75}, "size100": {145: 1}, "damp0": {142: 0}, "damp100": {142: 1},
                   "pre": {144: .5}, "w0": {146: 0}, "wet25": {143: .25}, "wet75": {143: .75}, "wet100": {143: 1}, "pan": {86: 0, 143: 1}}.items():
        add(f"f_reverb_{nm}", {**R, **ch}, CLICK, 6)
    for nm, ch in {"base": {}, "r25": {22: .25}, "r100": {22: 1}, "t25": {24: .25}, "t100": {24: 1}, "att": {21: .3}, "rel": {23: 1}, "off": {219: 0}}.items():
        add(f"f_comp_{nm}", {**SINE, 219: 1, 21: 0, 22: .5, 23: .2, 24: .5, 68: 1, 69: 1, **ch}, [(57, 100, 0, 3.0), (69, 100, 1.0, 2.0), (76, 100, 1.0, 2.0)], 3.4)
    import render_bank
    bank = bankdump.load(os.path.join(ROOT, "bank", "FactoryBank1.fxb"))
    for k in dict.fromkeys([1, 4, 10, 293, 84, 90, 217, 230] + list(range(7, 512, 13))):
        name, p = bank[k - 1]
        notes, dur = render_bank.phrase(name, p, 120)
        notes = [(n, v, a, b) for n, v, a, b in notes if a < 6]
        dur = min(dur, 7.5)
        full = {i: x for i, x in enumerate(p)}
        T.append((f"b_{k:03d}_wet", full, notes, dur))
        T.append((f"b_{k:03d}_dry", {**full, **{i: 0 for i in range(218, 225)}}, notes, dur))
    return T


def all_tests():
    return tests() + extra_tests()


def midi(notes):
    ev = []
    for n, v, a, b in notes:
        ev += [(bytes([0x90, n, v]), LEAD + a), (bytes([0x80, n, 0]), LEAD + b)]
    return sorted(ev, key=lambda e: e[1])


def set_all(params, values):
    for i, v in enumerate(values):
        if i < len(params) and abs(params[i].raw_value - v) > 1e-6:
            params[i].raw_value = float(v)


def dump_params(plug, path):
    """Nazwy i opisy wartosci. Tu beda gotowe jednostki, jesli wtyczka je podaje."""
    pts = [i / 20 for i in range(21)]
    with open(path, "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["nr", "nazwa", "jednostka", "wartosc"] + [f"@{x:.2f}" for x in pts])
        for i, q in enumerate(plug._parameters):
            def text(x):
                try:
                    return q.get_text_for_raw_value(x)
                except Exception:   # nie kazda wersja biblioteki lub wtyczka to potrafi
                    return ""
            w.writerow([i, q.name, getattr(q, "label", ""), f"{q.raw_value:.6g}"] + [text(x) for x in pts])


def match(plug, banks):
    """Najlepiej pasujacy preset sposrod bankow uzytkownika: (zgodne parametry, opis)."""
    have = [q.raw_value for q in plug._parameters]
    best = (0, "-")
    if len(have) < NPAR:
        return best
    for path in banks:
        for k, (name, p) in enumerate(bankdump.load(path)):
            ok = sum(abs(a - b) < .002 for a, b in zip(have, p))
            best = max(best, (ok, f"{os.path.basename(path)} {k + 1:03d} {name}"))
    return best


def find_plugin(path):
    if path:
        return path
    root = os.path.join(os.environ.get("CommonProgramFiles", r"C:\Program Files\Common Files"), "VST3")
    hits = glob.glob(os.path.join(root, "**", "Sylenth1*.vst3"), recursive=True)
    if not hits:
        raise SystemExit(f"Nie znalazlem Sylenth1.vst3 w {root}. Podaj --plugin \"sciezka\".")
    return hits[0]


def quit_now(code):
    """Konczy proces od razu: niektore wtyczki zawieszaja sie przy zamykaniu."""
    sys.stdout.flush()
    os._exit(code)


def child_check(path, out):
    from pedalboard import load_plugin
    plug = load_plugin(path)
    dump_params(plug, os.path.join(out, "params.csv"))
    ok, who = match(plug, sorted(glob.glob(os.path.join(ROOT, "bank", "*.fxb"))))
    print(f"Parametrow: {len(plug._parameters)}. Zgodnosc numeracji z bankiem: {ok}/{NPAR} ({who})")
    quit_now(0 if ok >= NPAR * .95 else 3)


def child_render(path, out, name):
    from pedalboard import load_plugin
    from pedalboard.io import AudioFile
    _, ch, notes, dur = next(t for t in all_tests() if t[0] == name)
    v = base()
    for i, x in ch.items():
        v[i] = x
    plug = load_plugin(path)
    set_all(list(plug._parameters), v)
    y = plug(midi(notes), duration=LEAD + dur, sample_rate=SR, num_channels=2, buffer_size=256, reset=True)
    tmp = os.path.join(out, "_tmp.wav")
    with AudioFile(tmp, "w", SR, 2, bit_depth=32) as f:
        f.write(y)
    os.replace(tmp, os.path.join(out, name + ".wav"))    # pelny plik albo zaden
    quit_now(0)


def run_child(args, limit):
    """Kod wyjscia podprocesu; None = przekroczony czas."""
    try:
        return subprocess.run([sys.executable, os.path.abspath(__file__)] + args, timeout=limit).returncode
    except subprocess.TimeoutExpired:
        return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plugin", help="pelna sciezka do Sylenth1.vst3")
    ap.add_argument("--only", default="", help="tylko testy o nazwach zaczynajacych sie od ...")
    ap.add_argument("--child", help=argparse.SUPPRESS)
    a = ap.parse_args()
    path = find_plugin(a.plugin)
    out = os.path.join(ROOT, "bank", "ref")
    os.makedirs(out, exist_ok=True)
    if a.child == "*check":
        child_check(path, out)
    if a.child:
        child_render(path, out, a.child)

    print("Wtyczka:", path, flush=True)
    code = run_child(["--plugin", path, "--child", "*check"], 180)
    if code == 3:
        raise SystemExit("Numeracja sie nie zgadza, wiec nie renderuje. Przenies tylko plik bank\\ref\\params.csv.")
    if code != 0:
        raise SystemExit(f"Wtyczka nie dala sie wczytac (kod {code}). Skopiuj komunikaty powyzej.")

    T = [t for t in all_tests() if t[0].startswith(tuple(a.only.split(',')))]
    with open(os.path.join(out, "tests.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["plik", "zmiany", "nuty"])
        for name, ch, notes, _ in T:
            w.writerow([name + ".wav", " ".join(f"{i}={x:.6g}" for i, x in ch.items()), notes])
    bad, streak = [], 0
    for k, (name, *_) in enumerate(T):
        if os.path.exists(os.path.join(out, name + ".wav")):
            continue                                     # wznowienie: gotowe pliki pomijamy
        print(f"{k + 1}/{len(T)} {name}", flush=True)
        for _ in range(2):
            code = run_child(["--plugin", path, "--child", name], 90)
            if code == 0:
                break
            print("   blad:", "przekroczony czas" if code is None else f"kod {code}", flush=True)
        streak = 0 if code == 0 else streak + 1
        if code != 0:
            bad.append(name)
        if streak == 3:
            print("Trzy bledy z rzedu, przerywam. Skopiuj komunikaty powyzej.")
            break
    print(f"Nieudane: {', '.join(bad) or 'brak'}. Pakuje wyniki...")
    print("Gotowe. Przenies ten plik:", shutil.make_archive(out, "zip", out))


if __name__ == "__main__":
    main()
