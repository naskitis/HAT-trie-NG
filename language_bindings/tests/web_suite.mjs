//
// Project: HAT-trie NG
// Version: 1.0
// File:    web_suite.mjs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// Shared by test_web.mjs (Emscripten build) - runs the common vectors plus payload/stats/error checks.
import { readFileSync, createReadStream, existsSync } from 'node:fs';
import { createInterface } from 'node:readline';
import assert from 'node:assert/strict';
import { payload_to_bytes } from '../bindings/web/hat_trie.js';

export async function run(HAT_trie, extra = {}, { payload32 = false } = {}) {
  const lim = payload32 ? 2n ** 32n - 1n : 2n ** 64n - 1n;
  const ds = await HAT_trie.init({ hash_slots: 2048, bucket_size_lim: 16384, ...extra });
  let n = 0;
  for (const line of readFileSync(new URL('./vectors.tsv', import.meta.url), 'utf8').split('\n')) {
    if (!line || line.startsWith('#')) continue;
    const [op, kh, arg, expect] = line.split('\t');
    if ((op === 'insert' || op === 'update') && BigInt(arg) > lim) continue;   // payload is 32-bit in a wasm32 test build
    if (op === 'search' && expect.startsWith('1:') && BigInt(expect.slice(2)) > lim) continue;
    const key = Uint8Array.from(Buffer.from(kh, 'hex')); n++;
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
  const st = ds.get_stats(); assert.equal(st.hash_slots, 2048); assert.ok(st.allocator && 'SIMD_details' in st); assert.ok(ds.version());

  // payloads: integer, 8-byte string, pointer to memory in the module's linear memory
  ds.insert('p-int', 7n); assert.equal(ds.search('p-int'), 7n);
  ds.insert('p-str', payload32 ? 'abcd' : '12345678');
  assert.equal(new TextDecoder().decode(payload_to_bytes(ds.search('p-str')).subarray(0, payload32 ? 4 : 8)), payload32 ? 'abcd' : '12345678');
  assert.throws(() => ds.insert('p-long', '123456789'), RangeError);
  const blk = ds.alloc(32); ds.view(blk, 15).set(new TextEncoder().encode('block of memory'));
  ds.insert('p-ptr', blk); assert.equal(ds.search('p-ptr'), blk);
  assert.equal(new TextDecoder().decode(ds.view(ds.search('p-ptr'), 5)), 'block'); ds.free(blk);
  ds.insert('p-null', null); assert.equal(ds.search('p-null'), 0n);

  for (let i = 0; i < 3000; i++) ds.insert('bulk-' + i, BigInt(i));     // forces WASM memory growth
  assert.equal(ds.search('bulk-2999'), 2999n); assert.equal(ds.search('héllo'), 42n);

  for (const bad of [{ hash_slots: 1, bucket_size_lim: 16384 }, { hash_slots: 2048, bucket_size_lim: 1 }]) {
    await assert.rejects(HAT_trie.init({ ...extra, ...bad }), RangeError);
  }
  assert.equal(typeof ds.destroy(), 'number'); assert.equal(ds.destroy(), undefined);

  // ---- random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
  const RANDOM = process.env.HAT_TRIE_RANDOM ?? new URL('./data/random.tsv', import.meta.url).pathname;
  if (existsSync(RANDOM)) {
    const mask = payload32 ? 0xFFFFFFFFn : (1n << 64n) - 1n;        // a wasm32 test build keeps 32-bit payloads
    async function* records(kind) {
      for await (const line of createInterface({ input: createReadStream(RANDOM), crlfDelay: Infinity })) {
        const [k, kh, p1, p2] = line.split('\t');
        if (k === kind) yield [Uint8Array.from(Buffer.from(kh, 'hex')), BigInt(p1) & mask, BigInt(p2) & mask];
      }
    }
    let nrand = 0;
    for (const [hash_slots, bucket_size_lim] of [[512, 16], [2048, 16384]]) {
      const t = await HAT_trie.init({ hash_slots, bucket_size_lim, ...extra }); nrand = 0;
      for await (const [key, p1] of records('P')) { assert.equal(t.insert(key, p1), true); nrand++; }
      for await (const [key, p1] of records('P')) { assert.equal(t.search(key), p1); assert.equal(t.insert(key, p1 + 1n), false); assert.equal(t.search(key), p1); }
      for await (const [key, , p2] of records('P')) { assert.equal(t.update(key, p2), true); assert.equal(t.search(key), p2); }
      for await (const [key] of records('A')) { assert.equal(t.search(key), undefined); assert.equal(t.update(key, 1n), false); assert.equal(t.remove(key), false); }
      let i = 0; for await (const [key] of records('P')) { if (i++ % 2 === 0) assert.equal(t.remove(key), true); }
      i = 0; for await (const [key, , p2] of records('P')) assert.equal(t.search(key), i++ % 2 === 0 ? undefined : p2);
      i = 0; for await (const [key] of records('P')) assert.equal(t.remove(key), i++ % 2 === 1);
      for await (const [key] of records('P')) assert.equal(t.search(key), undefined);
      assert.equal(t.get_stats().hash_slots, hash_slots); t.destroy();
    }
    console.log(`web: random workload OK (${nrand} keys x 2 configs)`);
  } else console.log('web: random workload skipped (run tests/gen_random.py)');
  console.log(`web: ${n} vectors OK`);
}
