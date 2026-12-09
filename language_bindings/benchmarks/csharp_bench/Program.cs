//
// Project: HAT-trie NG
// Version: 1.0
// File:    Program.cs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

using System.Diagnostics;
using HatTrie;
var keys = new List<byte[]>();
foreach (var l in File.ReadLines(args.Length > 0 ? args[0] : "../../tests/data/random.tsv")) { if (l[0] == 'P' && keys.Count < 10000) keys.Add(Convert.FromHexString(l.Split('\t')[1])); }
// Best of ROUNDS rounds, each on a fresh trie: insert (timed), untimed search passes (JIT warm-up), then PASSES timed passes.
const int ROUNDS = 5, PASSES = 100;
double ins = double.MaxValue, sea = double.MaxValue;
ulong sink = 0;
for (int round = 0; round < ROUNDS; round++)
{
    var ds = new HAT_trie(2048, 16384);
    var sw = Stopwatch.StartNew();
    for (int i = 0; i < keys.Count; i++) ds.Insert(keys[i], (ulong)(i + 1));
    ins = Math.Min(ins, sw.Elapsed.TotalNanoseconds / keys.Count);
    for (int w = 0; w < 20; w++) foreach (var k in keys) { ds.Search(k, out var p); sink += p.Bits; }
    sw.Restart();
    for (int r = 0; r < PASSES; r++) foreach (var k in keys) { ds.Search(k, out var p); sink += p.Bits; }
    sea = Math.Min(sea, sw.Elapsed.TotalNanoseconds / ((double)PASSES * keys.Count));
    ds.Dispose();
}
Console.WriteLine($"csharp   insert {ins,7:F0} ns/op   search {sea,7:F0} ns/op   (P/Invoke) {sink & 1}");
