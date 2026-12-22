#!/usr/bin/env python3
"""fxbinfo - odczyt kontenera .fxp/.fxb (format VST2, big-endian) i porownanie dwoch plikow.

Czyta tylko pliki presetow zapisane przez uzytkownika. Nie dotyka kodu zadnej wtyczki.

  python tools/fxbinfo.py info  bank.fxb
  python tools/fxbinfo.py diff  init.fxp cutoff50.fxp

Uklad wg VST2 SDK (vstfxstore.h):
  FXP: 'CcnK' size 'FxCk'|'FPCh' version fxID fxVersion numParams prgName[28]
       FxCk: float32[numParams]     FPCh: chunkSize + chunk
  FXB: 'CcnK' size 'FxBk'|'FBCh' version fxID fxVersion numPrograms future[128]
       (version 2: currentProgram int32 + future[124])
       FxBk: numPrograms * FXP      FBCh: chunkSize + chunk
"""
import math
import struct
import sys
import zlib
from collections import Counter


def u32(b, o): return struct.unpack_from(">I", b, o)[0]
def i32(b, o): return struct.unpack_from(">i", b, o)[0]
def tag(b, o): return b[o:o + 4].decode("latin-1")


def entropy(b):
    if not b:
        return 0.0
    c = Counter(b)
    return -sum(n / len(b) * math.log2(n / len(b)) for n in c.values())


def parse_fxp(b, o=0):
    if tag(b, o) != "CcnK":
        raise ValueError(f"brak 'CcnK' na offsecie {o}")
    size = u32(b, o + 4)
    magic = tag(b, o + 8)
    p = {"offset": o, "size": size + 8, "magic": magic, "version": u32(b, o + 12),
         "fxID": tag(b, o + 16), "fxVersion": u32(b, o + 20), "numParams": u32(b, o + 24),
         "name": b[o + 28:o + 56].split(b"\0")[0].decode("latin-1")}
    if magic == "FxCk":
        p["params"] = list(struct.unpack_from(f">{p['numParams']}f", b, o + 56))
    elif magic == "FPCh":
        n = u32(b, o + 56)
        p["chunk"] = b[o + 60:o + 60 + n]
    elif magic in ("FxBk", "FBCh"):
        return parse_fxb(b, o)
    else:
        raise ValueError(f"nieznany typ {magic!r}")
    return p


def parse_fxb(b, o=0):
    size = u32(b, o + 4)
    magic = tag(b, o + 8)
    version = u32(b, o + 12)
    bank = {"offset": o, "size": size + 8, "magic": magic, "version": version,
            "fxID": tag(b, o + 16), "fxVersion": u32(b, o + 20), "numPrograms": u32(b, o + 24)}
    if version >= 2:
        bank["currentProgram"] = i32(b, o + 28)
    body = o + 28 + 128
    if magic == "FxBk":
        progs, q = [], body
        for _ in range(bank["numPrograms"]):
            pr = parse_fxp(b, q)
            progs.append(pr)
            q += pr["size"]
        bank["programs"] = progs
    else:
        n = u32(b, body)
        bank["chunk"] = b[body + 4:body + 4 + n]
    return bank


def describe_chunk(ch):
    print(f"  chunk: {len(ch)} B, entropia {entropy(ch):.2f} bit/B (8.0 = wyglada na skompresowane/zaszyfrowane)")
    print(f"  poczatek: {ch[:32].hex(' ')}")
    if ch[:4] == b"1lys":
        print(f"  naglowek '1lys' wersja {struct.unpack_from('<I', ch, 4)[0]} + zlib: {len(zlib.decompress(ch[8:]))} B po rozpakowaniu")
    if len(ch) > 2 and ch[0] == 0x78 and ch[1] in (0x01, 0x5E, 0x9C, 0xDA):
        try:
            print(f"  zlib: rozpakowane {len(zlib.decompress(ch))} B")
        except zlib.error:
            print("  naglowek jak zlib, ale nie rozpakowuje sie")
    if b"<?xml" in ch[:64]:
        print("  wyglada na XML")


def cmd_info(path):
    b = open(path, "rb").read()
    d = parse_fxp(b)
    print(f"{path}: {d['magic']}  plugin {d['fxID']!r}  wersja {d['fxVersion']}  ({len(b)} B)")
    if "programs" in d:
        print(f"  bank z {len(d['programs'])} programami (parametry jako float)")
        for i, pr in enumerate(d["programs"][:8]):
            print(f"  {i:3d} {pr['name']!r:30} {pr['numParams']} param.")
    elif "numPrograms" in d:
        print(f"  bank, programow: {d['numPrograms']}, dane w jednym bloku (chunk)")
    else:
        print(f"  preset {d['name']!r}, parametrow: {d['numParams']}")
    if "chunk" in d:
        describe_chunk(d["chunk"])
    if "params" in d:
        print("  " + " ".join(f"{v:.3f}" for v in d["params"][:24]) + (" ..." if d["numParams"] > 24 else ""))


def payload(d):
    if "params" in d:
        return struct.pack(f">{len(d['params'])}f", *d["params"])
    ch = d.get("chunk", b"")
    if ch[:4] == b"1lys" and ch[8:9] == b"\x78":      # naglowek 8 B + zlib
        return zlib.decompress(ch[8:])
    return ch


def cmd_diff(a, b):
    da, db = parse_fxp(open(a, "rb").read()), parse_fxp(open(b, "rb").read())
    if "params" in da and "params" in db:
        for i, (x, y) in enumerate(zip(da["params"], db["params"])):
            if x != y:
                print(f"  param {i:3d}: {x:.6f} -> {y:.6f}")
        return
    pa, pb = payload(da), payload(db)
    print(f"  rozmiar: {len(pa)} vs {len(pb)} B")
    diffs = [i for i in range(min(len(pa), len(pb))) if pa[i] != pb[i]]
    print(f"  roznych bajtow: {len(diffs)}")
    for i in diffs[:64]:
        lo = i - i % 4
        fa = struct.unpack_from("<f", pa, lo)[0] if lo + 4 <= len(pa) else float("nan")
        fb = struct.unpack_from("<f", pb, lo)[0] if lo + 4 <= len(pb) else float("nan")
        print(f"  @{i:6d}: {pa[i]:02x} -> {pb[i]:02x}   (float LE @{lo}: {fa:.6g} -> {fb:.6g})")


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "info":
        for p in sys.argv[2:]:
            cmd_info(p)
    elif len(sys.argv) == 4 and sys.argv[1] == "diff":
        cmd_diff(sys.argv[2], sys.argv[3])
    else:
        print(__doc__)
        sys.exit(2)
