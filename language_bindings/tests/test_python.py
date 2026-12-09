#
# Project: HAT-trie NG
# Version: 1.0
# File:    test_python.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / "bindings" / "python"))
from hat_trie import HAT_trie, BACKEND

ds = HAT_trie(2048, 16384)
n = 0
for line in (pathlib.Path(__file__).with_name("vectors.tsv")).read_text().splitlines():
    if not line or line.startswith("#"): continue
    op, kh, arg, expect = line.split("\t"); key = bytes.fromhex(kh); n += 1
    try:
        if op == "insert": got = "1" if ds.insert(key, int(arg)) else "0"
        elif op == "update": got = "1" if ds.update(key, int(arg)) else "0"
        elif op == "remove": got = "1" if ds.remove(key) else "0"
        else:
            v = ds.search(key); got = "0" if v is None else f"1:{v}"
    except ValueError: got = "err"
    assert got == expect, f"{op} {kh[:16]}.. got {got!r} expected {expect!r}"
try: ds.insert(b"x" * 40000); assert False
except ValueError: pass
st = ds.get_stats(); assert st["hash_slots"] == 2048 and st["allocator"] and "SIMD_details" in st, st
assert ds.version()
big = b"abcXdef"                                  # keys are (pointer, length): a slice of a larger buffer
ds.insert(memoryview(big)[:3], 5); assert ds.search("abc") == 5 and ds.search(b"abcX") is None
ds["abc"] = 5; ds["abc"] = 6
assert ds["abc"] == 6 and "abc" in ds and "zzz" not in ds

# init failure
for bad in [(1, 16384), (2048, 1), (0, 200000)]:
    try: HAT_trie(*bad); assert False, bad
    except ValueError: pass
other = HAT_trie(2048, 8192); other.destroy()
other = HAT_trie(1024, 16384); other.destroy()        # different hash_slots is fine now

# payloads: integer, 8-byte string, pointer to caller-managed memory
import ctypes
from hat_trie import payload_to_bytes, payload_to_pointer
ds.insert("p-int", 2**64 - 1); assert ds.search("p-int") == 2**64 - 1
ds.insert("p-str", b"12345678"); assert payload_to_bytes(ds.search("p-str")) == b"12345678"
ds.insert("p-short", "abc"); assert payload_to_bytes(ds.search("p-short")) == b"abc\0\0\0\0\0"
try: ds.insert("p-long", b"123456789"); assert False
except ValueError: pass
buf = ctypes.create_string_buffer(b"block of memory", 32)
ds.insert("p-ptr", buf); ds.insert("p-addr", ctypes.addressof(buf)); ds.insert("p-null", None)
assert ds.search("p-ptr") == ds.search("p-addr") == ctypes.addressof(buf)
assert ctypes.string_at(payload_to_pointer(ds.search("p-ptr")), 5) == b"block"
assert ds.search("p-null") == 0
assert ds.destroy() is not None and ds.destroy() is None

# ---- random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
import os
RANDOM = pathlib.Path(os.environ.get("HAT_TRIE_RANDOM", pathlib.Path(__file__).with_name("data") / "random.tsv"))

def records(kind):
    with open(RANDOM) as f:
        for line in f:
            k, kh, p1, p2 = line.rstrip("\n").split("\t")
            if k == kind: yield bytes.fromhex(kh), int(p1), int(p2)

def workload(slots, limit):
    ds = HAT_trie(slots, limit); np = 0
    for key, p1, p2 in records("P"):
        assert ds.insert(key, p1) is True; np += 1
    for key, p1, p2 in records("P"):
        assert ds.search(key) == p1
        assert ds.insert(key, p1 + 1) is False and ds.search(key) == p1        # insert never overwrites
    for key, p1, p2 in records("P"):
        assert ds.update(key, p2) is True and ds.search(key) == p2
    for key, p1, p2 in records("A"):
        assert ds.search(key) is None and ds.update(key, 1) is False and ds.remove(key) is False
    for i, (key, p1, p2) in enumerate(records("P")):
        if i % 2 == 0: assert ds.remove(key) is True
    for i, (key, p1, p2) in enumerate(records("P")):
        assert ds.search(key) == (None if i % 2 == 0 else p2)
    for i, (key, p1, p2) in enumerate(records("P")):
        assert ds.remove(key) is (i % 2 == 1)
    for key, p1, p2 in records("P"):
        assert ds.search(key) is None
    assert ds.get_stats()["hash_slots"] == slots
    assert ds.destroy() is not None
    return np

if RANDOM.exists():
    for cfg in [(512, 16), (2048, 16384)]: nrand = workload(*cfg)
    print(f"python[{BACKEND}]: random workload OK ({nrand} keys x 2 configs)")
else:
    print("python: random workload skipped (run tests/gen_random.py)")
print(f"python[{BACKEND}]: {n} vectors OK")
