#
# Project: HAT-trie NG
# Version: 1.0
# File:    bench_python.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

import pathlib, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / "bindings" / "python"))
from hat_trie import HAT_trie, BACKEND

path = sys.argv[1] if len(sys.argv) > 1 else str(pathlib.Path(__file__).parent.parent / "tests" / "data" / "random.tsv")
keys = []
with open(path) as f:
    for line in f:
        if line[0] == "P" and len(keys) < 10000:
            keys.append(bytes.fromhex(line.split("\t")[1]))
# Best of ROUNDS rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then PASSES timed passes.
ROUNDS, PASSES = 5, 100
ins = sea = float("inf")
for _ in range(ROUNDS):
    ds = HAT_trie(2048, 16384)
    t0 = time.perf_counter()
    for i, k in enumerate(keys): ds.insert(k, i + 1)
    ins = min(ins, time.perf_counter() - t0)
    search = ds.search
    for k in keys: search(k)
    t0 = time.perf_counter()
    for _ in range(PASSES):
        for k in keys: search(k)
    sea = min(sea, time.perf_counter() - t0)
    del search
    ds.destroy()
print(f"python   insert {ins / len(keys) * 1e9:7.0f} ns/op   search {sea / (PASSES * len(keys)) * 1e9:7.0f} ns/op   ({BACKEND})")
