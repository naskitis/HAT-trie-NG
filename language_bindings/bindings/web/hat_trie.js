//
// Project: HAT-trie NG
// Version: 1.0
// File:    hat_trie.js
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// Browser / any-JS-runtime binding (WebAssembly).
//
//   import { HAT_trie } from './hat_trie.js';
//   const ds = await HAT_trie.init({ hash_slots: 2048, bucket_size_lim: 16384 });
//   ds.insert('foo', 1n);
//   ds.search('foo');          // 1n | undefined
//   ds.destroy();
//
// WebAssembly instantiation is asynchronous, so the constructor is HAT_trie.init() (it mirrors
// HAT_trie_init). The compiled module (hat_trie_wasm.js, built by `make wasm`) is loaded once and shared.

const MAX_KEY_LEN = 32767;
const ABI = 1;
const U64 = ['trie_size', 'trie_pack_capacity', 'hash_slots', 'bucket_size_lim', 'num_buckets', 'num_tries', 'max_trie_depth'];
const STR_ALLOCATOR = U64.length * 8, STR_SIMD = STR_ALLOCATOR + 64, STATS_SIZE = STR_SIMD + 128;
const MASK = (1n << 64n) - 1n;
const enc = new TextEncoder(), dec = new TextDecoder();

let modulePromise = null;
async function loadDefaultModule() {
  const { default: factory } = await import('./hat_trie_wasm.js');
  return factory();
}

// Turns a payload into the 64-bit word the trie stores: a BigInt or integer Number (0..2**64-1, an address
// from alloc() included), null/undefined (NULL), or a string / Uint8Array of at most 8 bytes (an 8-byte
// string, zero-padded). Strings are little-endian, which is what WebAssembly memory is.
function val(p) {
  if (p === null || p === undefined) return 0n;
  if (typeof p === 'bigint' || typeof p === 'number') {
    if (typeof p === 'number' && !Number.isSafeInteger(p)) throw new RangeError('use a BigInt for payloads above 2**53');
    const b = BigInt(p);
    if (b < 0n || b > MASK) throw new RangeError('payload must fit in an unsigned 64-bit integer');
    return b;
  }
  const bytes = typeof p === 'string' ? enc.encode(p) : p;
  if (!(bytes instanceof Uint8Array)) throw new TypeError('payload must be a BigInt, Number, string or Uint8Array');
  if (bytes.length > 8) throw new RangeError('an 8-byte string payload may be at most 8 bytes');
  const b8 = new Uint8Array(8); b8.set(bytes);
  return new DataView(b8.buffer).getBigUint64(0, true);
}

/** The 8 bytes of a payload as stored in memory (little-endian), as a Uint8Array. */
export function payload_to_bytes(p) {
  const b = new Uint8Array(8);
  new DataView(b.buffer).setBigUint64(0, BigInt(p), true);
  return b;
}

function check(rc) {
  if (rc >= 0) return rc;
  if (rc === -1) throw new Error('HAT_trie: out of memory');
  if (rc === -3) throw new RangeError(`HAT_trie: key longer than ${MAX_KEY_LEN} bytes`);
  throw new TypeError('HAT_trie: invalid argument');
}

const registry = new FinalizationRegistry(({ mod, h }) => { mod._hatw_destroy(h); });

/**
 * Dictionary of string|Uint8Array keys (<= 32767 bytes, empty allowed) to 8-byte payloads
 * (BigInt / 8-byte string / address of memory from alloc()). search() returns the payload as a BigInt.
 */
export class HAT_trie {
  #mod; #h; #scratch = 0; #scratchCap = 0; #out = 0;

  /**
   * HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit).
   * `module` is optional: a loaded Emscripten module (tests, custom builds); by default hat_trie_wasm.js is used.
   */
  static async init({ hash_slots = 0, bucket_size_lim = 0, module } = {}) {
    const mod = module ?? await (modulePromise ??= loadDefaultModule());
    if (mod._hatw_abi_version() !== ABI) throw new Error('hat_trie wasm: ABI mismatch');
    if (mod._hatw_stats_size() !== STATS_SIZE) throw new Error('hat_trie wasm: hat_stats layout mismatch');
    const h = mod._hatw_new(hash_slots, bucket_size_lim);
    if (!h) throw new RangeError('HAT_trie_init failed: hash_slots / bucket_size_lim out of range');
    const ds = new HAT_trie(mod, h);
    registry.register(ds, { mod, h }, ds);
    return ds;
  }

  constructor(mod, h) {
    this.#mod = mod; this.#h = h; this.#out = mod._hatw_malloc(8);
    if (!this.#out) { mod._hatw_destroy(h); throw new Error('HAT_trie: out of memory'); }
  }

  #handle() {
    if (!this.#h) throw new Error('HAT_trie is destroyed');
    return this.#h;
  }

  // Copies the key into WASM memory (the only copy: JS memory is not visible to WebAssembly) and returns
  // [address, length]. Memory may grow during malloc, so the heap view is fetched only after the allocation.
  #put(k) {
    let bytes, len, max;
    if (typeof k === 'string') { len = -1; max = k.length * 3; }          // worst case UTF-8 size: written in place below
    else if (k instanceof Uint8Array) { bytes = k; len = k.length; max = len; }
    else throw new TypeError('key must be a string or Uint8Array');
    if (max > this.#scratchCap) {
      if (this.#scratch) this.#mod._hatw_free(this.#scratch);
      this.#scratchCap = Math.max(max, 256);
      this.#scratch = this.#mod._hatw_malloc(this.#scratchCap);
      if (!this.#scratch) { this.#scratchCap = 0; throw new Error('HAT_trie: out of memory'); }
    }
    const heap = this.#mod.HEAPU8;
    if (len < 0) len = enc.encodeInto(k, heap.subarray(this.#scratch, this.#scratch + max)).written;   // no temporary array
    else heap.set(bytes, this.#scratch);
    return [this.#scratch, len];
  }

  /** true if the key was new; false if it already existed (payload unchanged). */
  insert(k, payload = 0n) { const [a, n] = this.#put(k); return check(this.#mod._hatw_insert(this.#handle(), a, n, val(payload))) === 1; }
  /** true if the key existed and was updated. */
  update(k, payload) { const [a, n] = this.#put(k); return check(this.#mod._hatw_update(this.#handle(), a, n, val(payload))) === 1; }
  /** true if the key existed and was removed. */
  remove(k) { const [a, n] = this.#put(k); return check(this.#mod._hatw_remove(this.#handle(), a, n)) === 1; }
  /** BigInt payload, or undefined if absent. */
  search(k) {
    const [a, n] = this.#put(k);
    if (check(this.#mod._hatw_search(this.#handle(), a, n, this.#out)) !== 1) return undefined;
    const heap = this.#mod.HEAPU8;
    return new DataView(heap.buffer, heap.byteOffset + this.#out, 8).getBigUint64(0, true);
  }

  /** Object of the stat_report fields (max_trie_depth is also returned by destroy()). */
  get_stats() {
    const size = STATS_SIZE, p = this.#mod._hatw_malloc(size);
    if (!p) throw new Error('HAT_trie: out of memory');
    try {
      check(this.#mod._hatw_get_stats(this.#handle(), p));
      const heap = this.#mod.HEAPU8, dv = new DataView(heap.buffer, heap.byteOffset + p, size), o = {};
      U64.forEach((n, i) => { o[n] = Number(dv.getBigUint64(i * 8, true)); });
      const str = (off, cap) => { const s = heap.subarray(p + off, p + off + cap); const z = s.indexOf(0); return dec.decode(z < 0 ? s : s.subarray(0, z)); };
      o.allocator = str(STR_ALLOCATOR, 64);
      o.SIMD_details = str(STR_SIMD, 128);
      return o;
    } finally { this.#mod._hatw_free(p); }
  }

  version() {
    const cap = 4096, p = this.#mod._hatw_malloc(cap);
    if (!p) throw new Error('HAT_trie: out of memory');
    try {
      this.#mod._hatw_version(this.#handle(), p, cap);
      const s = this.#mod.HEAPU8.subarray(p, p + cap);
      return dec.decode(s.subarray(0, s.indexOf(0)));
    } finally { this.#mod._hatw_free(p); }
  }

  // --- pointer payloads: addresses inside this module's linear memory -------------------------------
  /** Allocates `n` bytes in WASM memory; returns the address as a BigInt, ready to use as a payload. */
  alloc(n) {
    const p = this.#mod._hatw_malloc(n);
    if (!p) throw new Error('HAT_trie: out of memory');
    return BigInt(p);
  }
  free(address) { this.#mod._hatw_free(Number(address)); }
  /** A live Uint8Array over `len` bytes at a pointer payload. Re-create it after anything that may grow memory. */
  view(address, len) { const a = Number(address); return this.#mod.HEAPU8.subarray(a, a + len); }

  /** HAT_trie_destroy: returns the max trie depth (undefined if already destroyed). */
  destroy() {
    const h = this.#h; this.#h = 0;
    if (!h) return undefined;
    registry.unregister(this);
    const depth = Number(this.#mod._hatw_destroy(h));
    this.#mod._hatw_free(this.#out); if (this.#scratch) this.#mod._hatw_free(this.#scratch);
    this.#scratch = 0; this.#scratchCap = 0;
    return depth;
  }
  [Symbol.dispose]() { this.destroy(); }
}
