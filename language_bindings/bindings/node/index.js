//
// Project: HAT-trie NG
// Version: 1.0
// File:    index.js
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG for Node.js.
//
//   import { HAT_trie } from 'hat_trie';
//   const ds = new HAT_trie({ hash_slots: 2048, bucket_size_lim: 16384 });
//   ds.insert('foo', 1n); ds.search('foo');      // 1n | undefined
//
// BACKEND is 'addon' (a Node-API addon, native/hat_trie.node: fastest) or 'koffi' (an FFI fallback that needs
// native/libhat_trie.so and the koffi package). `make bindings` builds the addon when the Node headers are present.
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const require = createRequire(import.meta.url);
let native = null;
if (process.env.HAT_TRIE_BACKEND !== 'koffi') {
  try { native = require(join(dirname(fileURLToPath(import.meta.url)), 'native', 'hat_trie.node')); } catch { /* fall back */ }
}

// The addon's functions take the trie handle (a Node-API external) as their first argument; this class keeps it in a
// private field. (Passing a handle is much cheaper per call than Node-API's unwrap of a class instance.)
class AddonTrie {
  #h;
  /** hash_slots / bucket_size_lim: 0 or missing selects the library defaults. */
  constructor(opts) { this.#h = native.create(opts); }
  /** true if the key was new; false if it already existed (payload unchanged). */
  insert(key, payload) { return native.insert(this.#h, key, payload); }
  /** true if the key existed (payload replaced). */
  update(key, payload) {
    if (arguments.length < 2) throw new TypeError('update(key, payload)');
    return native.update(this.#h, key, payload);
  }
  /** true if the key existed. */
  remove(key) { return native.remove(this.#h, key); }
  /** BigInt payload, or undefined if absent. */
  search(key) { return native.search(this.#h, key); }
  /** Like search() but returns a Number (throws a RangeError above 2**53 - 1). */
  search_number(key) { return native.search_number(this.#h, key); }
  get_stats() { return native.get_stats(this.#h); }
  version() { return native.version(this.#h); }
  /** Frees the trie and returns its max trie depth; a second call returns undefined. */
  destroy() { return native.destroy(this.#h); }
}
Object.defineProperty(AddonTrie, 'name', { value: 'HAT_trie' });
if (Symbol.dispose) AddonTrie.prototype[Symbol.dispose] = function () { this.destroy(); };

const impl = native ? { HAT_trie: AddonTrie, payload_to_bytes: native.payload_to_bytes,
                        payload_from_pointer: native.payload_from_pointer, payload_to_view: native.payload_to_view }
                    : await import('./koffi_backend.js');

export const BACKEND = native ? 'addon' : 'koffi';
export const HAT_trie = impl.HAT_trie;
export const payload_to_bytes = impl.payload_to_bytes;
export const payload_from_pointer = impl.payload_from_pointer;
export const payload_to_view = impl.payload_to_view;
