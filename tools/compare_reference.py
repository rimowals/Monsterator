#!/usr/bin/env python3
"""compare_reference - te same testy w silniku Monsterator i w probkach wzorcowych.

  python tools/compare_reference.py --render sciezka/monrender --ref bank/ref [--only arp]

Miary: roznica poziomu (dB) i srednia roznica widma w pasmach 1/3 oktawy w czasie (dB, tylko pasma slyszalne).
"""
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import render_reference as rr  # noqa: E402

SR = 48000


def read_wav(path):
    b = open(path, "rb").read()
    i = b.index(b"data")
    return np.frombuffer(b[i + 8:], "<f4").reshape(-1, 2)


def write_jobs(path, jobs):
    """jobs: (plik, sekundy, bpm, 244 parametry, nuty)"""
    with open(path, "w") as f:
        for out, dur, bpm, raw, notes in jobs:
            f.write(f"job {out} {dur} {bpm}\nraw " + " ".join(f"{x:.7g}" for x in raw) + "\n")
            for n, v, a, b in notes:
                f.write(f"note {n} {v} {a} {b}\n")
            f.write("end\n")


def bands(x, n=2048):
    e = 25 * 2 ** (np.arange(0, 30) / 3)
    f = np.fft.rfftfreq(n, 1 / SR)
    w = np.hanning(n)
    out = []
    for i in range(0, len(x) - n, n // 2):
        s = sum(abs(np.fft.rfft(x[i:i + n, c] * w)) ** 2 for c in (0, 1))
        out.append([s[(f >= a) & (f < max(b, a + 24))].sum() for a, b in zip(e[:-1], e[1:])])
    return 10 * np.log10(np.array(out) / (n * n / 16) + 1e-12)


def distance(a, b):
    n = min(len(a), len(b))
    A, B = bands(a[:n]), bands(b[:n])
    top = max(A.max(), B.max())
    m = np.maximum(A, B) > top - 45
    lo = top - 55
    lev = 20 * np.log10((np.sqrt((b[:n] ** 2).mean()) + 1e-9) / (np.sqrt((a[:n] ** 2).mean()) + 1e-9))
    return lev, float(np.abs(np.maximum(A, lo) - np.maximum(B, lo))[m].mean())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--render", required=True)
    ap.add_argument("--ref", required=True)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    T = [t for t in rr.all_tests() if t[0].startswith(a.only)]
    with tempfile.TemporaryDirectory() as d:
        jobs = []
        for name, ch, notes, dur in T:
            v = rr.base()
            for i, x in ch.items():
                v[i] = x
            jobs.append((os.path.join(d, name + ".f32"), dur, 120, v, notes))
        write_jobs(os.path.join(d, "jobs.txt"), jobs)
        print(subprocess.run([a.render, os.path.join(d, "jobs.txt")], capture_output=True, text=True).stdout.strip())
        res = []
        for name, *_ in T:
            if not os.path.exists(os.path.join(a.ref, name + ".wav")):
                continue
            ref = read_wav(os.path.join(a.ref, name + ".wav"))[int(rr.LEAD * SR):]
            mine = np.fromfile(os.path.join(d, name + ".f32"), "<f4").reshape(-1, 2)
            res.append((name, *distance(ref, mine)))
    noise = {t[0] for t in T if t[1].get(92) == 1}         # dwa losowe szumy roznia sie same z siebie o ok. 3 dB
    bad = lambda r: r[2] > (6 if r[0] in noise else 3) or abs(r[1]) > 1.5   # noqa: E731
    for r in res:
        name, lev, dist = r
        print(f"{name:22} poziom {lev:+6.1f} dB   widmo {dist:5.1f} dB" + ("   <--" if bad(r) else ""))
    print(f"mediana widma {np.median([r[2] for r in res]):.1f} dB, testow z duza roznica: {sum(map(bad, res))}/{len(res)}")


if __name__ == "__main__":
    main()
