#
# Project: HAT-trie NG
# Version: 1.0
# File:    example.R
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# HAT-trie NG hello world (R).
#
# Copy into your own project: bindings/r/HAT.trie/  (an R source package; the C code is compiled when you install it):
#     R CMD INSTALL ../../bindings/r/HAT.trie
# Run:  Rscript example.R
#
# Every function is vectorised over keys: pass a whole character vector in one call (that is where R is fast).
library(HAT.trie)

ds <- HAT_trie_init(2048L, 16384L)        # HAT_trie_init(hash_slots, bucket_size_lim); HAT_trie_init() uses the defaults

print(HAT_trie_insert(ds, "apple", 1))                  # TRUE: new key, payload 1
print(HAT_trie_insert(ds, "apple", 9))                  # FALSE: already there, payload unchanged
print(HAT_trie_search(ds, "apple"))                     # 1
print(HAT_trie_search(ds, "pear"))                      # NA: not found
print(HAT_trie_update(ds, "apple", 2))                  # TRUE
print(HAT_trie_search(ds, "apple"))                     # 2
print(HAT_trie_remove(ds, "apple"))                     # TRUE
print(HAT_trie_search(ds, "apple"))                     # NA
print(HAT_trie_insert(ds, c("a", "b", "c"), c(1, 2, 3)))  # a whole batch in one call
cat("destroy (max depth) ->", HAT_trie_destroy(ds), "\n")  # frees the trie
