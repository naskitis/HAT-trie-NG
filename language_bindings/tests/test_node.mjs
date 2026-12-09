//
// Project: HAT-trie NG
// Version: 1.0
// File:    test_node.mjs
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
import { HAT_trie, BACKEND, payload_to_bytes, payload_from_pointer, payload_to_view } from '../bindings/node/index.js';
import assert from 'node:assert/strict';

const ds = new HAT_trie({ hash_slots: 2048, bucket_size_lim: 16384 });
let n = 0;
for (const line of readFileSync(new URL('./vectors.tsv', import.meta.url), 'utf8').split('\n')) {
  if (!line || line.startsWith('#')) continue;
  const [op, kh, arg, expect] = line.split('\t'); const key = Buffer.from(kh, 'hex'); n++;
  let got;
  try {
    if (op === 'insert') got = ds.insert(key, BigInt(arg)) ? '1' : '0';
    else if (op === 'update') got = ds.update(key, BigInt(arg)) ? '1' : '0';
    else if (op === 'remove') got = ds.remove(key) ? '1' : '0';
    else { const v = ds.search(key); got = v === undefined ? '0' : `1:${v}`; }
  } catch (e) { if (e instanceof RangeError || e instanceof TypeError) got = 'err'; else throw e; }
  assert.equal(got, expect, `${op} ${kh.slice(0, 16)}..`);
}
ds.insert('héllo', 42); assert.equal(ds.search('héllo'), 42n);
const big = Buffer.from('abcXdef'); ds.insert(big.subarray(0, 3), 5n); assert.equal(ds.search('abc'), 5n);   // slice of a larger buffer
assert.equal(ds.search_number('héllo'), 42); assert.equal(ds.search_number('no-such-key'), undefined);
assert.throws(() => (ds.insert('p-big', 2n ** 60n), ds.search_number('p-big')), RangeError);
const st = ds.get_stats(); assert.equal(st.hash_slots, 2048); assert.ok(st.allocator && 'SIMD_details' in st); assert.ok(ds.version());

for (const bad of [{ hash_slots: 1, bucket_size_lim: 16384 }, { hash_slots: 2048, bucket_size_lim: 1 }]) assert.throws(() => new HAT_trie(bad), RangeError);
new HAT_trie({ hash_slots: 2048, bucket_size_lim: 8192 }).destroy();
new HAT_trie({ hash_slots: 1024, bucket_size_lim: 16384 }).destroy();   // different hash_slots is fine now

// payloads: integer, 8-byte string, pointer to memory you manage
ds.insert('p-max', 2n ** 64n - 1n); assert.equal(ds.search('p-max'), 2n ** 64n - 1n);
ds.insert('p-str', '12345678'); assert.equal(payload_to_bytes(ds.search('p-str')).toString(), '12345678');
ds.insert('p-short', Buffer.from('abc')); assert.deepEqual([...payload_to_bytes(ds.search('p-short'))], [97, 98, 99, 0, 0, 0, 0, 0]);
assert.throws(() => ds.insert('p-long', '123456789'), RangeError);
const block = Buffer.from('block of memory');
ds.insert('p-ptr', payload_from_pointer(block)); assert.equal(ds.search('p-ptr'), payload_from_pointer(block));
assert.equal(Buffer.from(payload_to_view(ds.search('p-ptr'), 5)).toString(), 'block');
ds.insert('p-null', null); assert.equal(ds.search('p-null'), 0n);
assert.equal(typeof ds.destroy(), 'number'); assert.equal(ds.destroy(), undefined);

// ---- random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
import { createReadStream, existsSync } from 'node:fs';
import { createInterface } from 'node:readline';
const RANDOM = process.env.HAT_TRIE_RANDOM ?? new URL('./data/random.tsv', import.meta.url).pathname;
async function* records(kind) {
  for await (const line of createInterface({ input: createReadStream(RANDOM), crlfDelay: Infinity })) {
    const [k, kh, p1, p2] = line.split('\t');
    if (k === kind) yield [Buffer.from(kh, 'hex'), BigInt(p1), BigInt(p2)];
  }
}
async function workload(hash_slots, bucket_size_lim) {
  const ds = new HAT_trie({ hash_slots, bucket_size_lim }); let np = 0;
  for await (const [key, p1] of records('P')) { assert.equal(ds.insert(key, p1), true); np++; }
  for await (const [key, p1] of records('P')) {
    assert.equal(ds.search(key), p1);
    assert.equal(ds.insert(key, p1 + 1n), false); assert.equal(ds.search(key), p1);   // insert never overwrites
  }
  for await (const [key, , p2] of records('P')) { assert.equal(ds.update(key, p2), true); assert.equal(ds.search(key), p2); }
  for await (const [key] of records('A')) {
    assert.equal(ds.search(key), undefined); assert.equal(ds.update(key, 1n), false); assert.equal(ds.remove(key), false);
  }
  let i = 0; for await (const [key] of records('P')) { if (i++ % 2 === 0) assert.equal(ds.remove(key), true); }
  i = 0; for await (const [key, , p2] of records('P')) assert.equal(ds.search(key), i++ % 2 === 0 ? undefined : p2);
  i = 0; for await (const [key] of records('P')) assert.equal(ds.remove(key), i++ % 2 === 1);
  for await (const [key] of records('P')) assert.equal(ds.search(key), undefined);
  assert.equal(ds.get_stats().hash_slots, hash_slots);
  assert.equal(typeof ds.destroy(), 'number');
  return np;
}
if (existsSync(RANDOM)) {
  let nrand = 0;
  for (const cfg of [[512, 16], [2048, 16384]]) nrand = await workload(...cfg);
  console.log(`node[${BACKEND}]: random workload OK (${nrand} keys x 2 configs)`);
} else console.log('node: random workload skipped (run tests/gen_random.py)');
console.log(`node[${BACKEND}]: ${n} vectors OK`);
