<?php
//
// Project: HAT-trie NG
// Version: 1.0
// File:    example.php
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG hello world (PHP, needs ext-ffi).
//
// Copy into your own project: bindings/php/  (src/HAT_trie.php and native/libhat_trie.so, keep them together).
// Here `make bindings` links it as ./hat_trie.
//
// Run:  php example.php
require __DIR__ . '/hat_trie/src/HAT_trie.php';

$ds = new HAT_trie(2048, 16384);                 // HAT_trie_init(hash_slots, bucket_size_lim); new HAT_trie() uses the defaults

var_dump_line('insert apple        ->', $ds->insert('apple', 1));    // true: new key, payload 1
var_dump_line('insert apple again  ->', $ds->insert('apple', 9));    // false: already there, payload unchanged
var_dump_line('search apple        ->', $ds->search('apple'));       // 1
var_dump_line('search pear         ->', $ds->search('pear'));        // null: not found
var_dump_line('update apple        ->', $ds->update('apple', 2));    // true
var_dump_line('search apple        ->', $ds->search('apple'));       // 2
var_dump_line('remove apple        ->', $ds->remove('apple'));       // true
var_dump_line('search apple        ->', $ds->search('apple'));       // null
var_dump_line('destroy (max depth) ->', $ds->destroy());             // frees the trie

function var_dump_line(string $label, mixed $v): void { echo $label, ' ', var_export($v, true), "\n"; }
