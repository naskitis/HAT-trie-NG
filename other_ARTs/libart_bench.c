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

/* libart_bench.c - benchmark wrapper for armon/libart (C, BSD-3-Clause), same harness as the others. */
#include "libart/src/art.h"

static art_tree tree;
static uint64_t unique_keys = 0;

/* libart: keys are byte strings with an explicit length, so the NUL terminator is passed as part of the
 * key (len + 1), as in its own tests. art_insert returns the previous value (NULL if the key was new),
 * so a non-NULL dummy payload is stored: a NULL payload could not be told apart from "new". */
#define DS_LABEL "libart"
#define DS_INIT() art_tree_init(&tree)
#define DS_INSERT(key, len, payload) ((art_insert(&tree, (const unsigned char *)(key), (int)(len) + 1, (void *)1) == NULL) ? (++unique_keys, 1) : 0)
#define DS_SEARCH(key, len, outp) (art_search(&tree, (const unsigned char *)(key), (int)(len) + 1) != NULL)
#define DS_DELETE(key, len) (art_delete(&tree, (const unsigned char *)(key), (int)(len) + 1) != NULL)
#define DS_PRINT_DETAILS() do { \
  printf(INDENT "Type = libart (armon/libart): Node4/16/48/256, hybrid prefix, lazy expansion, tagged-pointer leaves\n"); \
  printf(INDENT "allocator = malloc/calloc (one allocation per node and per leaf)\n"); \
  printf(INDENT "max inline prefix = %d bytes\n", MAX_PREFIX_LEN); \
  printf(INDENT "payload size = 8 bytes (dummy non-NULL value stored)\n"); \
  printf(INDENT "num keys = %" PRIu64 "\n", (uint64_t)art_size(&tree)); \
} while (0)

#include "harness.h"
