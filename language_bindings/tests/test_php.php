<?php
//
// Project: HAT-trie NG
// Version: 1.0
// File:    test_php.php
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

function fail(string $m): never { fwrite(STDERR, "FAIL $m\n"); exit(1); }

$ds = new HAT_trie(2048, 16384);
$n = 0;
foreach (file(__DIR__ . '/vectors.tsv', FILE_IGNORE_NEW_LINES) as $line) {
    if ($line === '' || $line[0] === '#') continue;
    [$op, $kh, $arg, $expect] = explode("\t", $line);
    $key = hex2bin($kh); $n++;
    try {
        $got = match ($op) {
            'insert' => $ds->insert($key, (int)$arg) ? '1' : '0',
            'update' => $ds->update($key, (int)$arg) ? '1' : '0',
            'remove' => $ds->remove($key) ? '1' : '0',
            'search' => (($v = $ds->search($key)) === null) ? '0' : "1:$v",
        };
    } catch (LengthException | InvalidArgumentException) { $got = 'err'; }
    if ($got !== $expect) fail("$op " . substr($kh, 0, 16) . " got $got expected $expect");
}
$st = $ds->get_stats();
if (!($st['hash_slots'] === 2048 && $st['allocator'] !== '' && isset($st['SIMD_details']) && $ds->version() !== '')) fail('stats');

foreach ([[1, 16384], [2048, 1]] as [$s, $b]) {
    try { new HAT_trie($s, $b); fail("init $s/$b should fail"); } catch (InvalidArgumentException) {}
}
(new HAT_trie(2048, 8192))->destroy();
(new HAT_trie(1024, 16384))->destroy();   // different hash_slots is fine now

// payloads: integer, 8-byte string, pointer to memory you manage
$ds->insert('p-neg', -1); if ($ds->search('p-neg') !== -1) fail('raw 64-bit word');
$ds->insert('p-str', '12345678'); if (HAT_trie::payload_to_bytes($ds->search('p-str')) !== '12345678') fail('8-byte string');
$ds->insert('p-short', 'abc'); if (HAT_trie::payload_to_bytes($ds->search('p-short')) !== "abc\0\0\0\0\0") fail('short string');
try { $ds->insert('p-long', '123456789'); fail('long string'); } catch (LengthException) {}
$ffi = FFI::cdef();
$block = $ffi->new('char[32]'); FFI::memcpy($block, 'block of memory', 15);
if (extension_loaded('hat_trie')) {          // native extension: a pointer payload is its integer address
    $addr = FFI::cast('uintptr_t', FFI::addr($block))->cdata;
    $ds->insert('p-ptr', $addr); $ds->insert('p-arr', $addr);
    $u = $ffi->new('uint64_t'); $u->cdata = $ds->search('p-ptr');
    $ptr = $ffi->new('void *'); FFI::memcpy(FFI::addr($ptr), FFI::addr($u), 8);
} else {                                      // FFI class: CData pointers and arrays are accepted directly
    $ds->insert('p-ptr', FFI::cast('void *', FFI::addr($block)));   // a pointer
    $ds->insert('p-arr', $block);                                    // an owned array: its address
    $ptr = HAT_trie::payload_to_pointer($ds->search('p-ptr'));
}
if ($ds->search('p-ptr') !== $ds->search('p-arr')) fail('pointer vs array address');
if (FFI::string(FFI::cast('char *', $ptr), 5) !== 'block') fail('pointer payload');
$ds->insert('p-null', null); if ($ds->search('p-null') !== 0) fail('null payload');
if (!($ds->destroy() !== null && $ds->destroy() === null)) fail('destroy');

// ---- random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
$random = getenv('HAT_TRIE_RANDOM') ?: __DIR__ . '/data/random.tsv';
function records(string $path, string $kind): Generator {
    $f = fopen($path, 'r');
    while (($line = fgets($f)) !== false) {
        [$k, $kh, $p1, $p2] = explode("\t", rtrim($line, "\n"));
        if ($k === $kind) yield [hex2bin($kh), (int)$p1, (int)$p2];
    }
    fclose($f);
}
function workload(string $path, int $slots, int $limit): int {
    $ds = new HAT_trie($slots, $limit); $np = 0;
    foreach (records($path, 'P') as [$key, $p1]) { if ($ds->insert($key, $p1) !== true) fail('insert'); $np++; }
    foreach (records($path, 'P') as [$key, $p1]) {
        if ($ds->search($key) !== $p1) fail('search');
        if ($ds->insert($key, $p1 + 1) !== false || $ds->search($key) !== $p1) fail('insert overwrote');
    }
    foreach (records($path, 'P') as [$key, $p1, $p2]) { if ($ds->update($key, $p2) !== true || $ds->search($key) !== $p2) fail('update'); }
    foreach (records($path, 'A') as [$key]) { if ($ds->search($key) !== null || $ds->update($key, 1) !== false || $ds->remove($key) !== false) fail('absent'); }
    $i = 0; foreach (records($path, 'P') as [$key]) { if ($i++ % 2 === 0 && $ds->remove($key) !== true) fail('remove even'); }
    $i = 0; foreach (records($path, 'P') as [$key, $p1, $p2]) { if ($ds->search($key) !== ($i++ % 2 === 0 ? null : $p2)) fail('search after remove'); }
    $i = 0; foreach (records($path, 'P') as [$key]) { if ($ds->remove($key) !== ($i++ % 2 === 1)) fail('second remove'); }
    foreach (records($path, 'P') as [$key]) { if ($ds->search($key) !== null) fail('search after all removed'); }
    if ($ds->get_stats()['hash_slots'] !== $slots) fail('stats');
    if ($ds->destroy() === null) fail('destroy');
    return $np;
}
if (file_exists($random)) {
    foreach ([[512, 16], [2048, 16384]] as [$s, $l]) $nrand = workload($random, $s, $l);
    echo "php[" . (extension_loaded('hat_trie') ? 'extension' : 'FFI') . "]: random workload OK ($nrand keys x 2 configs)\n";
} else echo "php: random workload skipped (run tests/gen_random.py)\n";
echo "php[" . (extension_loaded('hat_trie') ? 'extension' : 'FFI') . "]: $n vectors OK\n";
