//
// Project: HAT-trie NG
// Version: 1.0
// File:    koffi_backend.js
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// Fallback backend: koffi (FFI). Used when the native addon (native/hat_trie.node) has not been built.
import koffi from 'koffi';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import { endianness } from 'node:os';

const ABI = 1;
const MAX_KEY_LEN = 32767;
const ext = { darwin: 'dylib', win32: 'dll' }[process.platform] ?? 'so';
const libPath = process.env.HAT_TRIE_LIB ?? join(dirname(fileURLToPath(import.meta.url)), 'native', `libhat_trie.${ext}`);

const lib = koffi.load(libPath);
koffi.opaque('hat_trie');
const abi = lib.func('uint32_t hat_abi_version(void)');
if (abi() !== ABI) throw new Error(`${libPath}: ABI ${abi()} != expected ${ABI}`);

const U64 = ['trie_size', 'trie_pack_capacity', 'hash_slots', 'bucket_size_lim', 'num_buckets', 'num_tries', 'max_trie_depth'];
koffi.struct('hat_stats', {
  ...Object.fromEntries(U64.map((n) => [n, 'uint64_t'])),
  allocator: koffi.array('char', 64, 'String'),
  SIMD_details: koffi.array('char', 128, 'String'),
});

const hat_new = lib.func('hat_trie *hat_new(uint32_t hash_slots, uint32_t bucket_size_lim)');
const hat_free = lib.func('uint64_t hat_free(hat_trie *t)');
const hat_insert = lib.func('int hat_insert(hat_trie *t, const uint8_t *key, size_t len, uint64_t value)');
const hat_update = lib.func('int hat_update(hat_trie *t, const uint8_t *key, size_t len, uint64_t value)');
const hat_remove = lib.func('int hat_remove(hat_trie *t, const uint8_t *key, size_t len)');
const hat_search = lib.func('int hat_search(hat_trie *t, const uint8_t *key, size_t len, _Out_ uint64_t *out)');
const hat_get_stats = lib.func('int hat_get_stats(hat_trie *t, _Out_ hat_stats *out)');
const hat_version = lib.func('size_t hat_version(hat_trie *t, _Out_ uint8_t *buf, size_t cap)');

// Keys are (pointer, length): a string becomes a UTF-8 Buffer, a Buffer/Uint8Array is passed as it is (no copy).
const key = (k) => (typeof k === 'string' ? Buffer.from(k, 'utf8') : k);
const LE = endianness() === 'LE';
const MASK = (1n << 64n) - 1n;

/**
 * Turns a payload into the 64-bit word the trie stores. Accepts a BigInt or integer Number (0..2**64-1, an
 * address included), null/undefined (NULL), a string or Uint8Array of at most 8 bytes (an 8-byte string,
 * zero-padded), or a koffi pointer object (its address). For a Buffer's memory use payload_from_pointer(buf).
 */
const val = (p) => {
  if (p === null || p === undefined) return 0n;
  if (typeof p === 'bigint' || typeof p === 'number') {
    if (typeof p === 'number' && !Number.isSafeInteger(p)) throw new RangeError('use a BigInt for payloads above 2**53');
    const b = BigInt(p);
    if (b < 0n || b > MASK) throw new RangeError('payload must fit in an unsigned 64-bit integer');
    return b;
  }
  if (typeof p === 'string') return pack8(Buffer.from(p, 'utf8'));
  if (p instanceof Uint8Array) return pack8(p);   // a Buffer / Uint8Array is an 8-byte string, never a pointer
  return BigInt(koffi.address(p));                // a koffi pointer: its address
};
const pack8 = (bytes) => {
  if (bytes.length > 8) throw new RangeError('an 8-byte string payload may be at most 8 bytes');
  const b = Buffer.alloc(8); b.set(bytes);
  return LE ? b.readBigUInt64LE() : b.readBigUInt64BE();
};

/** The 8 bytes of a payload as stored in memory (native byte order), as a Buffer. */
export const payload_to_bytes = (p) => {
  const b = Buffer.alloc(8);
  if (LE) b.writeBigUInt64LE(BigInt(p)); else b.writeBigUInt64BE(BigInt(p));
  return b;
};
/** Address of a koffi pointer or Buffer, as a BigInt payload. The memory stays yours to manage. */
export const payload_from_pointer = (ptr) => BigInt(koffi.address(ptr));
/** A view over `len` bytes of memory at a pointer payload (koffi.view); the memory is yours to keep alive. */
export const payload_to_view = (p, len) => koffi.view(BigInt(p), len);
const check = (rc) => {
  if (rc >= 0) return rc;
  if (rc === -1) throw new Error('HAT_trie: out of memory');
  if (rc === -3) throw new RangeError(`HAT_trie: key longer than ${MAX_KEY_LEN} bytes`);
  throw new TypeError('HAT_trie: invalid argument');
};

const registry = new FinalizationRegistry((h) => { hat_free(h); });

/**
 * Dictionary of string|Uint8Array keys (<= 32767 bytes, empty allowed) to 8-byte payloads: a BigInt,
 * an 8-byte string, or a pointer to memory you manage (see val()). search() returns the payload as a BigInt.
 * The C handle is thread-safe; a Node object stays on the JS thread that created it.
 */
export class HAT_trie {
  #h;
  /** HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit). */
  constructor({ hash_slots = 0, bucket_size_lim = 0 } = {}) {
    this.#h = hat_new(hash_slots, bucket_size_lim);
    if (!this.#h) {
      throw new RangeError('HAT_trie_init failed: hash_slots / bucket_size_lim out of range');
    }
    registry.register(this, this.#h, this);
  }
  #handle() {
    if (!this.#h) throw new Error('HAT_trie is destroyed');
    return this.#h;
  }
  /** true if the key was new; false if it already existed (payload unchanged). */
  insert(k, payload = 0n) { const b = key(k); return check(hat_insert(this.#handle(), b, b.length, val(payload))) === 1; }
  /** true if the key existed and was updated. */
  update(k, payload) { const b = key(k); return check(hat_update(this.#handle(), b, b.length, val(payload))) === 1; }
  /** true if the key existed and was removed. */
  remove(k) { const b = key(k); return check(hat_remove(this.#handle(), b, b.length)) === 1; }
  /** BigInt payload, or undefined if absent. */
  search(k) {
    const b = key(k), out = [0n];
    return check(hat_search(this.#handle(), b, b.length, out)) === 1 ? BigInt(out[0]) : undefined;
  }
  /** Like search() but returns a Number (throws a RangeError above 2**53 - 1). */
  search_number(k) {
    const v = this.search(k);
    if (v === undefined) return undefined;
    if (v > 9007199254740991n) throw new RangeError('payload above 2**53 - 1: use search() (BigInt)');
    return Number(v);
  }
  /** Object of the stat_report fields (max_trie_depth is returned by destroy()). */
  get_stats() {
    const out = [{}];
    check(hat_get_stats(this.#handle(), out));
    const r = out[0], o = {};
    for (const n of U64) o[n] = Number(r[n]);
    o.allocator = r.allocator; o.SIMD_details = r.SIMD_details;
    return o;
  }
  version() {
    const buf = Buffer.alloc(4096);
    hat_version(this.#handle(), buf, buf.length);
    return buf.toString('utf8', 0, buf.indexOf(0));
  }
  /** HAT_trie_destroy: returns the max trie depth (undefined if already destroyed). */
  destroy() {
    const h = this.#h; this.#h = null;
    if (!h) return undefined;
    registry.unregister(this);
    return Number(hat_free(h));
  }
  [Symbol.dispose]() { this.destroy(); }
}
