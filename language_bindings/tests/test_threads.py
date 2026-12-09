#
# Project: HAT-trie NG
# Version: 1.0
# File:    test_threads.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""Threads share one HAT_trie. With the ctypes backend the GIL is released during every call, so this is genuinely
parallel; with the extension backend calls are serialised by the GIL. Either way the handle must stay consistent."""
import os, pathlib, sys, threading
if os.environ.get("HAT_THREADING") == "single":
    print("skip   test_threads: single-threaded build (no locks), a shared handle is not supported"); sys.exit(0)
sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / "bindings" / "python"))
from hat_trie import HAT_trie, BACKEND

NW, NR, KEYS = 4, 4, 5000
ds = HAT_trie()
done = threading.Event()
errors = []
def v1(t, k): return 16 * (t * KEYS + k + 1)
def v2(t, k): return v1(t, k) + 8
def key(t, k): return f"t{t}/{k}".encode()

def writer(t):
    for k in range(KEYS):
        if ds.insert(key(t, k), v1(t, k)) is not True: errors.append(f"insert {t} {k}")
    for k in range(1, KEYS, 2):
        if ds.update(key(t, k), v2(t, k)) is not True: errors.append(f"update {t} {k}")
    for k in range(0, KEYS, 4):
        if ds.remove(key(t, k)) is not True: errors.append(f"remove {t} {k}")

def reader(seed):
    x = seed
    while not done.is_set():
        x = (x * 6364136223846793005 + 1442695040888963407) & (2**64 - 1)
        t, k = (x >> 33) % NW, (x >> 40) % KEYS
        v = ds.search(key(t, k))
        if v is not None and v not in (v1(t, k), v2(t, k)): errors.append(f"bad value {v} for {t} {k}")
        if (x & 0xFF) == 0: ds.get_stats(); ds.version()

ws = [threading.Thread(target=writer, args=(t,)) for t in range(NW)]
rs = [threading.Thread(target=reader, args=(i + 1,)) for i in range(NR)]
for th in rs + ws: th.start()
for th in ws: th.join()
done.set()
for th in rs: th.join()

for t in range(NW):
    for k in range(KEYS):
        want = None if k % 4 == 0 else (v2(t, k) if k & 1 else v1(t, k))
        got = ds.search(key(t, k))
        if got != want: errors.append(f"final {t} {k}: {got} != {want}")
assert not errors, errors[:5]
print(f"python[{BACKEND}]: threads OK ({NW} writers, {NR} readers)")
