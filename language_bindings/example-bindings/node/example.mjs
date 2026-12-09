//
// Project: HAT-trie NG
// Version: 1.0
// File:    example.mjs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG hello world (Node.js, ESM).
//
// Copy into your own project: bindings/node/  (index.js, package.json and native/libhat_trie.so),
// then depend on it:  "hat_trie": "file:path/to/node"  in package.json, and run `npm install`
// (that also installs its only dependency, koffi).
//
// Run:  npm install && node example.mjs
import { HAT_trie } from 'hat_trie';

const ds = new HAT_trie({ hash_slots: 2048, bucket_size_lim: 16384 });   // HAT_trie_init; new HAT_trie() uses the defaults

console.log('insert apple        ->', ds.insert('apple', 1n));   // true: new key, payload 1n (payloads are BigInt)
console.log('insert apple again  ->', ds.insert('apple', 9n));   // false: already there, payload unchanged
console.log('search apple        ->', ds.search('apple'));       // 1n
console.log('search pear         ->', ds.search('pear'));        // undefined: not found
console.log('update apple        ->', ds.update('apple', 2n));   // true
console.log('search apple        ->', ds.search('apple'));       // 2n
console.log('remove apple        ->', ds.remove('apple'));       // true
console.log('search apple        ->', ds.search('apple'));       // undefined
console.log('destroy (max depth) ->', ds.destroy());             // frees the trie
