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

// HAT-trie NG hello world (C#, .NET 10).   Run:  dotnet run
using HatTrie;

var ds = new HAT_trie(2048, 16384);   // HAT_trie_init(hash_slots, bucket_size_lim); new HAT_trie() uses the defaults

Console.WriteLine($"insert apple        -> {ds.Insert("apple", 1)}");        // True: new key, payload 1
Console.WriteLine($"insert apple again  -> {ds.Insert("apple", 9)}");        // False: already there
Console.WriteLine($"search apple        -> {ds.Search("apple", out Payload p)} {p.Bits}");   // True 1
Console.WriteLine($"search pear         -> {ds.Search("pear", out _)}");     // False: not found
Console.WriteLine($"update apple        -> {ds.Update("apple", 2)}");        // True
Console.WriteLine($"search apple        -> {ds.Search("apple", out p)} {p.Bits}");           // True 2
Console.WriteLine($"remove apple        -> {ds.Remove("apple")}");           // True
Console.WriteLine($"search apple        -> {ds.Search("apple", out _)}");    // False
Console.WriteLine($"destroy (max depth) -> {ds.Destroy()}");                 // frees the trie (`using var ds = ...` does this too)
