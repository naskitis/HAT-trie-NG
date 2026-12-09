#
# Project: HAT-trie NG
# Version: 1.0
# File:    bench_r.R
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

suppressMessages(library(HAT.trie))
here <- dirname(normalizePath(sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE)[1])))
lines <- readLines(file.path(here, "..", "tests", "data", "random.tsv"), n = 10000)
keys <- lapply(strsplit(lines, "\t", fixed = TRUE), function(x) { h <- if (length(x) > 3) x[2] else ""; if (nchar(h)) as.raw(strtoi(substring(h, seq(1, nchar(h), 2), seq(2, nchar(h), 2)), 16L)) else raw(0) })
tm <- function(expr) { t0 <- Sys.time(); force(expr); as.numeric(Sys.time() - t0, units = "secs") }
# Best of 5 rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then 100 timed passes.
ins <- Inf; sea <- Inf
for (round in 1:5) {
  ds <- HAT_trie_init(2048L, 16384L)
  ins <- min(ins, tm(HAT_trie_insert(ds, keys, seq_along(keys))))
  invisible(HAT_trie_search(ds, keys))
  sea <- min(sea, tm(for (r in 1:100) HAT_trie_search(ds, keys)))
  if (round < 5) HAT_trie_destroy(ds)
}
cat(sprintf("r        insert %7.0f ns/op   search %7.0f ns/op   (.Call, vectorised, raw keys)\n", ins / length(keys) * 1e9, sea / (100 * length(keys)) * 1e9))
one <- keys[1]; t0 <- system.time(for (r in 1:100000) HAT_trie_search(ds, one))[["elapsed"]]
cat(sprintf("r        search one key per call: %7.0f ns/call (R-level call overhead dominates; batch your keys)\n", t0 / 100000 * 1e9))
