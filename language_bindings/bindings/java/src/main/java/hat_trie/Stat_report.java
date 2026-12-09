//
// Project: HAT-trie NG
// Version: 1.0
// File:    Stat_report.java
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

package hat_trie;

/** The C stat_report returned by get_stats(). */
public record Stat_report(
        long trie_size, long trie_pack_capacity, long hash_slots, long bucket_size_lim, long num_buckets, long num_tries,
        long max_trie_depth, String allocator, String SIMD_details) {
}
