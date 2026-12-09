<?php
//
// Project: HAT-trie NG
// Version: 1.0
// File:    bench_php.php
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

require __DIR__ . '/../bindings/php/src/HAT_trie.php';
$path = $argv[1] ?? __DIR__ . '/../tests/data/random.tsv';
$keys = [];
$f = fopen($path, 'r');
while (($line = fgets($f)) !== false && count($keys) < 10000) { if ($line[0] === 'P') $keys[] = hex2bin(explode("\t", $line)[1]); }
// Best of ROUNDS rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then PASSES timed passes.
const ROUNDS = 5; const PASSES = 100;
$ins = $sea = PHP_FLOAT_MAX;
for ($round = 0; $round < ROUNDS; $round++) {
    $ds = new HAT_trie(2048, 16384);
    $t0 = hrtime(true);
    foreach ($keys as $i => $k) $ds->insert($k, $i + 1);
    $ins = min($ins, hrtime(true) - $t0);
    foreach ($keys as $k) $ds->search($k);
    $t0 = hrtime(true);
    for ($r = 0; $r < PASSES; $r++) foreach ($keys as $k) $ds->search($k);
    $sea = min($sea, hrtime(true) - $t0);
    $ds->destroy();
}
printf("php      insert %7.0f ns/op   search %7.0f ns/op   (%s)\n", $ins / count($keys), $sea / (PASSES * count($keys)), extension_loaded('hat_trie') ? 'extension' : 'FFI');
