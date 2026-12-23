#!/usr/bin/env python3
"""make_bank - bank .fxb -> bank/bank.bin dla plytki (wgrywany osobno pod adres 0x71000000).

  python tools/make_bank.py bank/FactoryBank1.fxb

Uklad: 'MONB', liczba brzmien, liczba parametrow, 0 (uint32 LE), potem rekordy: nazwa 36 B + 244 x float32.
Plik zawiera Twoj bank, wiec zostaje w bank/ (poza Gitem).
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bankdump  # noqa: E402

if len(sys.argv) != 2:
    sys.exit(__doc__)
P = bankdump.load(sys.argv[1])
out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "bank", "bank.bin")
with open(out, "wb") as f:
    f.write(struct.pack("<4sIII", b"MONB", len(P), bankdump.NPAR, 0))
    for name, p in P:
        f.write(name.encode("latin-1", "replace")[:35].ljust(36, b"\0") + struct.pack(f"<{bankdump.NPAR}f", *p))
print(f"{out}: {len(P)} brzmien, {os.path.getsize(out)} B")
