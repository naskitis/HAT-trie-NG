#!/usr/bin/env python3
#
# Project: HAT-trie NG
# Version: 1.0
# File:    gen_random.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""Generates the random workload every binding streams through (tests/data/random.tsv).

    python3 tests/gen_random.py [--count 10000] [--seed 12345] [--out tests/data/random.tsv]

One record per line: kind <TAB> key_hex <TAB> payload1 <TAB> payload2
  kind P  a key that gets inserted (payload1), updated (payload2), then removed
  kind A  a key that is never inserted (search/update/remove must miss)
Keys are 0..2000 bytes without NUL bytes (so R and MATLAB char keys can carry them too; embedded NULs are covered by
the shared vectors): short/long, ASCII, UTF-8 and raw bytes, many
sharing prefixes so the trie bursts. Payloads are random 63-bit values (portable to PHP's signed ints).
"""
import argparse, pathlib, random

ap = argparse.ArgumentParser()
ap.add_argument("--count", type=int, default=10000)
ap.add_argument("--seed", type=int, default=12345)
ap.add_argument("--out", default=str(pathlib.Path(__file__).with_name("data") / "random.tsv"))
a = ap.parse_args()
rnd = random.Random(a.seed)

ASCII = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./:"
CODEPOINTS = [(0xA1, 0x24F), (0x370, 0x3FF), (0x4E00, 0x4FFF), (0x1F300, 0x1F5FF)]   # Latin, Greek, CJK, emoji
PREFIXES = [("http://example.com/" + rnd.choice(ASCII) * rnd.randint(1, 4)).encode() for _ in range(40)] + \
           [bytes(rnd.randint(1, 255) for _ in range(rnd.randint(1, 6))) for _ in range(40)]

def length():
    r = rnd.random()
    return rnd.randint(1, 40) if r < 0.70 else rnd.randint(41, 300) if r < 0.95 else rnd.randint(301, 2000)

def body(n):
    style = rnd.random()
    if style < 0.45:
        return "".join(rnd.choice(ASCII) for _ in range(n)).encode()
    if style < 0.75:
        out = b""
        while len(out) < n:
            lo, hi = rnd.choice(CODEPOINTS)
            out += chr(rnd.randint(lo, hi)).encode()
        return out[:n].decode("utf-8", "ignore").encode()
    return bytes(rnd.randint(1, 255) for _ in range(n))

def make_key():
    k = body(length())
    if rnd.random() < 0.30:
        k = rnd.choice(PREFIXES) + k[: rnd.randint(1, 20)]
    return k[:2000]

def payload():
    r = rnd.random()
    return 0 if r < 0.02 else rnd.randint(1, 255) if r < 0.10 else rnd.getrandbits(63)

seen = {b""}
present = [b""]                      # the empty key is supported, so exercise it once
while len(present) < a.count:
    k = make_key()
    if k not in seen:
        seen.add(k); present.append(k)
absent = []
while len(absent) < max(1, a.count // 5):
    k = make_key()
    if k not in seen:
        seen.add(k); absent.append(k)

out = pathlib.Path(a.out)
out.parent.mkdir(parents=True, exist_ok=True)
with out.open("w") as f:
    for kind, keys in (("P", present), ("A", absent)):
        for k in keys:
            f.write(f"{kind}\t{k.hex()}\t{payload()}\t{payload()}\n")
print(f"{len(present)} present + {len(absent)} absent keys -> {out}")
