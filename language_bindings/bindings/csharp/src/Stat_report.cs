//
// Project: HAT-trie NG
// Version: 1.0
// File:    Stat_report.cs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

namespace HatTrie;

/// <summary>The C stat_report returned by Get_stats().</summary>
public sealed record Stat_report(
    ulong trie_size, ulong trie_pack_capacity, ulong hash_slots, ulong bucket_size_lim, ulong num_buckets,
    ulong num_tries, ulong max_trie_depth, string allocator, string SIMD_details);
