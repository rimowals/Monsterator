#!/usr/bin/env python3
"""render_bank - brzmienia z banku zagrane silnikiem Monsterator (na razie bez efektow).

  python tools/render_bank.py --render sciezka/monrender 1 4 10      wybrane numery -> bank/render/
  python tools/render_bank.py --render sciezka/monrender --all       kontrola calego banku, bez zapisu
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bankdump  # noqa: E402
from compare_reference import write_jobs  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BPM = 128


def phrase(name, p, bpm=BPM):
    """Krotka fraza dobrana do rodzaju brzmienia: (nuty, sekundy)."""
    q = 60 / bpm
    if p[217] >= .5:                                                       # arpeggiator
        ch = [[57], [53], [48], [55]] if bankdump.MODES[round(p[9] * 9)] == "Step" else [[57, 60, 64], [53, 57, 60], [48, 52, 55], [55, 59, 62]]
        return [(n, 100, 4 * q * i, 4 * q * (i + 1) - .01) for i, c in enumerate(ch) for n in c], 16 * q + 1
    if name.startswith("BS"):
        seq = [33, 33, 45, 33, 36, 33, 43, 40]
        return [(n, 90 + 30 * (i % 2 == 0), q * i / 2 * 1.0, q * i / 2 + q * .4) for i, n in enumerate(seq * 2)], 8 * q + 1
    if name.startswith(("PD", "ORG", "CH")):
        return [(n, 90, 8 * q * i, 8 * q * (i + 1) - .1) for i, c in enumerate([[45, 57, 60, 64], [41, 57, 60, 65]]) for n in c], 16 * q + 2
    seq = [69, 72, 76, 74, 72, 67, 69, 64]
    return [(n, 100, q * i, q * (i + .9)) for i, n in enumerate(seq)], 8 * q + 1.5


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("nr", type=int, nargs="*")
    ap.add_argument("--render", required=True)
    ap.add_argument("--bank", default=os.path.join(ROOT, "bank", "FactoryBank1.fxb"))
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    P = bankdump.load(a.bank)
    nums = range(1, len(P) + 1) if a.all else a.nr
    out = os.path.join(ROOT, "bank", "render")
    with tempfile.TemporaryDirectory() as d:
        jobs = []
        for k in nums:
            name, p = P[k - 1]
            notes, dur = phrase(name, p)
            jobs.append((os.path.join(d, f"{k}.f32"), round(dur, 3), BPM, p, notes))
        write_jobs(os.path.join(d, "j.txt"), jobs)
        r = subprocess.run([a.render, os.path.join(d, "j.txt")], capture_output=True, text=True)
        print(r.stdout.strip() or f"blad renderowania: {r.returncode} {r.stderr}")
        silent, loud = [], []
        for k in nums:
            y = np.fromfile(os.path.join(d, f"{k}.f32"), "<f4").reshape(-1, 2)
            pk = float(np.abs(y).max()) if np.isfinite(y).all() else float("nan")
            name = P[k - 1][0]
            if not pk > 1e-3:
                silent.append(f"{k:03d} {name}")
            if not pk < 4:
                loud.append(f"{k:03d} {name} ({pk:.1f})")
            if not a.all:
                os.makedirs(out, exist_ok=True)
                path = os.path.join(out, f"{k:03d}_{re.sub(r'[^A-Za-z0-9]+', '_', name).strip('_')}.wav")
                with wave.open(path, "wb") as w:
                    w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
                    w.writeframes((np.clip(y * (.8 / max(pk, 1e-6)), -1, 1) * 32767).astype("<i2").tobytes())
                print(f"{path}   szczyt {pk:.2f}")
        if a.all:
            print(f"cisza: {len(silent)}", silent)
            print(f"za glosno lub NaN: {len(loud)}", loud)


if __name__ == "__main__":
    main()
