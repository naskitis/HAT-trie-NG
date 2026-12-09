#
# Project: HAT-trie NG
# Version: 1.0
# File:    example.exs
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# HAT-trie NG hello world (Elixir).   Run:  mix run example.exs
{:ok, ds} = HAT_trie.init(2048, 16384)   # HAT_trie_init(hash_slots, bucket_size_lim); HAT_trie.init() uses the defaults

IO.inspect(HAT_trie.insert(ds, "apple", 1), label: "insert apple       ")        # true: new key, payload 1
IO.inspect(HAT_trie.insert(ds, "apple", 9), label: "insert apple again ")        # false: already there
IO.inspect(HAT_trie.search(ds, "apple"), label: "search apple       ")           # 1
IO.inspect(HAT_trie.search(ds, "pear"), label: "search pear        ")            # nil: not found
IO.inspect(HAT_trie.update(ds, "apple", 2), label: "update apple       ")        # true
IO.inspect(HAT_trie.search(ds, "apple"), label: "search apple       ")           # 2
IO.inspect(HAT_trie.remove(ds, "apple"), label: "remove apple       ")           # true
IO.inspect(HAT_trie.search(ds, "apple"), label: "search apple       ")           # nil
IO.inspect(HAT_trie.destroy(ds), label: "destroy (max depth)")                   # frees the trie
