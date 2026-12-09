//
// Project: HAT-trie NG
// Version: 1.0
// File:    bench_node.mjs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

import { readFileSync } from 'node:fs';
import { HAT_trie, BACKEND } from '../bindings/node/index.js';
const path = process.argv[2] ?? new URL('../tests/data/random.tsv', import.meta.url).pathname;
const keys = [];
for (const line of readFileSync(path, 'utf8').split('\n')) { if (line[0] === 'P' && keys.length < 10000) keys.push(Buffer.from(line.split('\t')[1], 'hex')); }
// Best of ROUNDS rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then PASSES timed passes.
const ROUNDS = 5, PASSES = 100;
let ins = Infinity, sea = Infinity, seaN = Infinity;
for (let round = 0; round < ROUNDS; round++) {
  const ds = new HAT_trie({ hash_slots: 2048, bucket_size_lim: 16384 });
  let t0 = process.hrtime.bigint();
  keys.forEach((k, i) => ds.insert(k, BigInt(i + 1)));
  ins = Math.min(ins, Number(process.hrtime.bigint() - t0));
  for (const k of keys) { ds.search(k); ds.search_number(k); }
  t0 = process.hrtime.bigint();
  for (let r = 0; r < PASSES; r++) for (const k of keys) ds.search(k);
  sea = Math.min(sea, Number(process.hrtime.bigint() - t0));
  t0 = process.hrtime.bigint();
  for (let r = 0; r < PASSES; r++) for (const k of keys) ds.search_number(k);
  seaN = Math.min(seaN, Number(process.hrtime.bigint() - t0));
  ds.destroy();
}
console.log(`node     search_number ${(seaN / (PASSES * keys.length)).toFixed(0).padStart(7)} ns/op`);
console.log(`node     insert ${(ins / keys.length).toFixed(0).padStart(7)} ns/op   search ${(sea / (PASSES * keys.length)).toFixed(0).padStart(7)} ns/op   (${BACKEND})`);
