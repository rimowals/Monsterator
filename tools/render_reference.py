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


def render(plug, outdir, only=None):
    from pedalboard.io import AudioFile
    params = list(plug._parameters)
    zero, T = base(), tests()
    if only:
        T = [t for t in T if t[0].startswith(only)]
    with open(os.path.join(outdir, "tests.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["plik", "zmiany", "nuty", "szczyt"])
        for k, (name, ch, notes, dur) in enumerate(T):
            v = list(zero)
            for i, x in ch.items():
                v[i] = x
            set_all(params, v)
            y = plug(midi(notes), duration=LEAD + dur, sample_rate=SR, num_channels=2, buffer_size=256, reset=True)
            with AudioFile(os.path.join(outdir, name + ".wav"), "w", SR, 2, bit_depth=32) as f:
                f.write(y)
            w.writerow([name + ".wav", " ".join(f"{i}={x:.6g}" for i, x in ch.items()), notes, f"{abs(y).max():.5f}"])
            print(f"\r{k + 1}/{len(T)} {name:24}", end="", flush=True)
    print()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plugin", help="pelna sciezka do Sylenth1.vst3")
    ap.add_argument("--only", help="tylko testy o nazwach zaczynajacych sie od ...")
    a = ap.parse_args()
    from pedalboard import load_plugin

    path = a.plugin
    if not path:
        root = os.path.join(os.environ.get("CommonProgramFiles", r"C:\Program Files\Common Files"), "VST3")
        hits = glob.glob(os.path.join(root, "**", "Sylenth1*.vst3"), recursive=True)
        if not hits:
            raise SystemExit(f"Nie znalazlem Sylenth1.vst3 w {root}. Podaj --plugin \"sciezka\".")
        path = hits[0]
    out = os.path.join(ROOT, "bank", "ref")
    os.makedirs(out, exist_ok=True)
    print("Laduje:", path)
    plug = load_plugin(path)
    dump_params(plug, os.path.join(out, "params.csv"))
    print(f"Parametrow: {len(plug._parameters)}, zapisane w {os.path.join(out, 'params.csv')}")

    ok, who = match(plug, sorted(glob.glob(os.path.join(ROOT, "bank", "*.fxb"))))
    print(f"Zgodnosc numeracji z bankiem: {ok}/{NPAR} (preset: {who})")
    if ok < NPAR * .95:
        raise SystemExit("Numeracja sie nie zgadza, wiec nie renderuje. Wystarczy mi plik params.csv.")
    render(plug, out, a.only)
    print("Gotowe:", out)


if __name__ == "__main__":
    main()
