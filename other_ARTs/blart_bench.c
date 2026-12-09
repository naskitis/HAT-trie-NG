// Project: HAT-trie NG
// Version: 1.0
// File:    Makefile
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

/* blart_bench.c - benchmark wrapper for blart (Rust, MIT/Apache-2.0) through the C ABI in blart_ffi/. */
#include <stddef.h>
typedef struct blart_map blart_map;
#ifdef __cplusplus
extern "C" {
#endif
blart_map *blart_new(void);
int blart_insert(blart_map *m, const unsigned char *key, size_t len, size_t value);
int blart_get(const blart_map *m, const unsigned char *key, size_t len, size_t *out);
int blart_remove(blart_map *m, const unsigned char *key, size_t len);
size_t blart_len(const blart_map *m);
#ifdef __cplusplus
}
#endif

static blart_map *tree;

/* blart owns a CString copy of every key passed to insert (a duplicate key allocates and frees one). */
#define DS_LABEL "blart"
#define DS_INIT() (tree = blart_new())
#define DS_INSERT(key, len, payload) blart_insert(tree, (const unsigned char *)(key), (len), (size_t)(payload))
#define DS_SEARCH(key, len, outp) blart_get(tree, (const unsigned char *)(key), (len), (size_t *)(outp))
#define DS_DELETE(key, len) blart_remove(tree, (const unsigned char *)(key), (len))
#define DS_PRINT_DETAILS() do { \
  printf(INDENT "Type = blart 0.6.0 (Rust): adaptive radix tree, keys stored as CString\n"); \
  printf(INDENT "allocator = Rust global allocator (glibc malloc)\n"); \
  printf(INDENT "payload size = 8 bytes (usize)\n"); \
  printf(INDENT "num keys = %" PRIu64 "\n", (uint64_t)blart_len(tree)); \
} while (0)

#include "harness.h"
