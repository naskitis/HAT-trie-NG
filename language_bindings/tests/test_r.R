#
# Project: HAT-trie NG
# Version: 1.0
# File:    test_r.R
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Runs tests/vectors.tsv and the random workload against the R package (install it first: R CMD INSTALL).
suppressMessages(library(HAT.trie))
here <- dirname(normalizePath(sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE)[1])))
unhex <- function(h) if (nchar(h) == 0) raw(0) else as.raw(strtoi(substring(h, seq(1, nchar(h), 2), seq(2, nchar(h), 2)), 16L))
stopifnot_eq <- function(got, want, what) if (!identical(got, want)) stop(sprintf("%s: got %s, want %s", what, format(got), format(want)))

ds <- HAT_trie_init(2048L, 16384L)
n <- 0L
for (line in readLines(file.path(here, "vectors.tsv"))) {
  if (line == "" || startsWith(line, "#")) next
  f <- strsplit(line, "\t", fixed = TRUE)[[1]]; if (length(f) < 4) f <- c(f, rep("", 4 - length(f)))   # empty key
  op <- f[1]; key <- list(unhex(f[2])); arg <- f[3]; expect <- f[4]
  if (op %in% c("insert", "update") && nchar(arg) > 16) next        # payloads above 2^53 are not numeric in R (raw below)
  if (op == "search" && startsWith(expect, "1:") && nchar(expect) > 17) next
  got <- tryCatch(switch(op,
    insert = if (HAT_trie_insert(ds, key, as.numeric(arg))) "1" else "0",
    update = if (HAT_trie_update(ds, key, as.numeric(arg))) "1" else "0",
    remove = if (HAT_trie_remove(ds, key)) "1" else "0",
    search = { v <- HAT_trie_search(ds, key); if (is.na(v)) "0" else paste0("1:", format(v, scientific = FALSE)) }),
    error = function(e) "err")
  if (op %in% c("insert", "update", "search") && expect != "err" && startsWith(expect, "1:") == FALSE && FALSE) next
  stopifnot_eq(got, expect, paste(op, substr(f[2], 1, 16)))
  n <- n + 1L
}
# vectorised API, character keys, UTF-8, strings and raw payloads
stopifnot(identical(HAT_trie_insert(ds, c("apple", "pear", "héllo"), c(1, 2, 3)), c(TRUE, TRUE, TRUE)))
stopifnot(identical(HAT_trie_search(ds, c("apple", "plum", "héllo")), c(1, NA, 3)))
stopifnot(identical(HAT_trie_insert(ds, "str", "12345678"), TRUE))
stopifnot(identical(rawToChar(HAT_trie_search(ds, "str", as = "raw")[[1]]), "12345678"))
invisible(HAT_trie_insert(ds, "max", list(as.raw(rep(255, 8)))))
stopifnot(identical(HAT_trie_search(ds, "max", as = "raw")[[1]], as.raw(rep(255, 8))))
stopifnot(inherits(tryCatch(HAT_trie_search(ds, "max"), error = function(e) e), "error"))   # > 2^53 as numeric is refused
stopifnot(HAT_trie_raw_to_payload(HAT_trie_payload_to_raw(123456789)) == 123456789)
st <- HAT_trie_get_stats(ds); stopifnot(st$hash_slots == 2048, nzchar(st$allocator), nzchar(HAT_trie_version(ds)))
for (bad in list(c(1L, 16384L), c(2048L, 1L))) stopifnot(inherits(tryCatch(HAT_trie_init(bad[1], bad[2]), error = function(e) e), "error"))
invisible(HAT_trie_destroy(HAT_trie_init(1024L, 16384L)))
stopifnot(HAT_trie_destroy(ds) > 0, is.na(HAT_trie_destroy(ds)))
stopifnot(inherits(tryCatch(HAT_trie_search(ds, "x"), error = function(e) e), "error"))

# ---- random workload: stream tests/data/random.tsv in batches, vectorised calls
random <- Sys.getenv("HAT_TRIE_RANDOM", file.path(here, "data", "random.tsv"))
if (file.exists(random)) {
  records <- function(kind, fn, chunk = 2000L) {            # fn(index_start, keys(list of raw), p1, p2) per batch
    con <- file(random, "r"); on.exit(close(con)); i <- 0L
    repeat {
      lines <- readLines(con, n = chunk); if (!length(lines)) break
      f <- strsplit(lines, "\t", fixed = TRUE); f <- f[vapply(f, `[`, "", 1) == kind]
      if (!length(f)) next
      keys <- lapply(f, function(x) unhex(if (length(x) > 3) x[2] else ""))
      pay <- function(j) vapply(f, function(x) as.numeric(substring(x[length(x) - 2 + j], nchar(x[length(x) - 2 + j]) - 14)), 0)   # last 15 digits: exact in a double
      fn(i, keys, pay(1), pay(2)); i <- i + length(f)
    }
  }
  for (cfg in list(c(512L, 16L), c(2048L, 16384L))) {
    d <- HAT_trie_init(cfg[1], cfg[2]); np <- 0L
    records("P", function(i, k, p1, p2) { stopifnot(all(HAT_trie_insert(d, k, p1))); np <<- np + length(k) })
    records("P", function(i, k, p1, p2) { stopifnot(identical(HAT_trie_search(d, k), p1), !any(HAT_trie_insert(d, k, p1 + 1)), identical(HAT_trie_search(d, k), p1)) })
    records("P", function(i, k, p1, p2) { stopifnot(all(HAT_trie_update(d, k, p2)), identical(HAT_trie_search(d, k), p2)) })
    records("A", function(i, k, p1, p2) { stopifnot(all(is.na(HAT_trie_search(d, k))), !any(HAT_trie_update(d, k, 1)), !any(HAT_trie_remove(d, k))) })
    records("P", function(i, k, p1, p2) { even <- (i + seq_along(k) - 1L) %% 2L == 0L; stopifnot(all(HAT_trie_remove(d, k[even]))) })
    records("P", function(i, k, p1, p2) { even <- (i + seq_along(k) - 1L) %% 2L == 0L; stopifnot(identical(HAT_trie_search(d, k), ifelse(even, NA_real_, p2))) })
    records("P", function(i, k, p1, p2) { even <- (i + seq_along(k) - 1L) %% 2L == 0L; stopifnot(identical(HAT_trie_remove(d, k), !even)) })
    records("P", function(i, k, p1, p2) stopifnot(all(is.na(HAT_trie_search(d, k)))))
    stopifnot(HAT_trie_get_stats(d)$hash_slots == cfg[1]); HAT_trie_destroy(d)
  }
  cat(sprintf("r: random workload OK (%d keys x 2 configs)\n", np))
} else cat("r: random workload skipped (run tests/gen_random.py)\n")
cat(sprintf("r: %d vectors OK\n", n))
