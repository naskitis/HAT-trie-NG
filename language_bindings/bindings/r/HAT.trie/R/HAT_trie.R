#
# Project: HAT-trie NG
# Version: 1.0
# File:    HAT_trie.R
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

#' HAT-trie NG dictionary
#'
#' Names follow the C API. Every operation is vectorised over `keys` (a character vector, or a list of raw
#' vectors for binary keys), so one call handles a whole batch.
#'
#' Payloads are 8-byte words: numeric (whole numbers up to 2^53), character (at most 8 bytes each) or a list of
#' raw vectors (at most 8 bytes each: the exact 64-bit word). Payloads are recycled over the keys.
#'
#' @examples
#' ds <- HAT_trie_init(2048L, 16384L)
#' HAT_trie_insert(ds, c("apple", "pear"), c(1, 2))   # TRUE TRUE
#' HAT_trie_search(ds, c("apple", "plum"))            # 1 NA
#' HAT_trie_destroy(ds)
#' @name HAT_trie
NULL

#' @export
HAT_trie_init <- function(hash_slots = 0L, bucket_size_lim = 0L) .Call(hat_r_init, as.integer(hash_slots), as.integer(bucket_size_lim))

#' @export
HAT_trie_insert <- function(ds, keys, payload = 0) .Call(hat_r_insert, ds, keys, payload)

#' @export
HAT_trie_update <- function(ds, keys, payload) .Call(hat_r_update, ds, keys, payload)

#' @export
HAT_trie_remove <- function(ds, keys) .Call(hat_r_remove, ds, keys)

#' @param as `"numeric"` (default; `NA` for absent keys) or `"raw"` (a list with a raw(8) per key, `NULL` if absent).
#' @export
HAT_trie_search <- function(ds, keys, as = c("numeric", "raw")) .Call(hat_r_search, ds, keys, identical(match.arg(as), "raw"))

#' @export
HAT_trie_get_stats <- function(ds) .Call(hat_r_get_stats, ds)

#' @export
HAT_trie_version <- function(ds) .Call(hat_r_get_version, ds)

#' Frees the trie and returns its max trie depth (`NA` if it was already destroyed).
#' @export
HAT_trie_destroy <- function(ds) .Call(hat_r_destroy, ds)

#' The 8 bytes of a numeric payload as stored in memory (native byte order), as a raw vector.
#' @export
HAT_trie_payload_to_raw <- function(x) {
  stopifnot(length(x) == 1, is.finite(x), x >= 0, x == floor(x), x <= 2^53)
  bytes <- raw(8)
  for (i in 1:8) { bytes[i] <- as.raw(x %% 256); x <- x %/% 256 }
  if (.Platform$endian == "big") rev(bytes) else bytes
}

#' The numeric value of an 8-byte payload word (error above 2^53).
#' @export
HAT_trie_raw_to_payload <- function(r) {
  stopifnot(is.raw(r), length(r) == 8)
  if (.Platform$endian == "big") r <- rev(r)
  v <- sum(as.numeric(r) * 256^(0:7))
  if (v > 2^53) stop("payload above 2^53 cannot be represented as numeric")
  v
}

#' @export
print.HAT_trie <- function(x, ...) { cat("<HAT_trie>\n"); invisible(x) }
