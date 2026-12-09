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

// artsync_bench.cpp - benchmark wrapper for flode/ARTSynchronized, single-threaded ART_unsynchronized::Tree
// (C++, the ART implementation published alongside Leis et al.'s synchronization work). Same harness as the others.
#include "ARTSynchronized/ART/Tree.h"
#include <cstdlib>
#include <cstring>

// The tree stores only a 64-bit TID per key and calls loadKey(TID) to fetch the key (as in a database, where the
// key lives in the table). For a standalone string set the wrapper must supply that storage, so each NEW key is
// copied (4-byte length + bytes + NUL) and the TID is the pointer to the copy. It is bump-allocated from malloc'd
// 64 MiB chunks; compile with -DARTSYNC_KEYS_MALLOC to use one malloc per key instead.
static uint64_t unique_keys = 0, keystore_bytes = 0;
#ifndef ARTSYNC_KEYS_MALLOC
static char *ks_cur = nullptr, *ks_end = nullptr;
#endif

static char *keystore_alloc(size_t n) {
  n = (n + 7) & ~(size_t)7;
  keystore_bytes += n;
#ifdef ARTSYNC_KEYS_MALLOC
  return (char *)malloc(n);
#else
  if ((size_t)(ks_end - ks_cur) < n) {
    size_t csz = n > ((size_t)64 << 20) ? n : ((size_t)64 << 20);
    ks_cur = (char *)malloc(csz);
    if (!ks_cur) { fprintf(stderr, "out of memory\n"); exit(1); }
    ks_end = ks_cur + csz;
  }
  char *p = ks_cur;
  ks_cur += n;
  return p;
#endif
}

static void loadKey(TID tid, Key &key) {
  const char *p = reinterpret_cast<const char *>(tid);
  uint32_t len;
  memcpy(&len, p, 4);
  key.set(p + 4, len);                          // len includes the NUL terminator
}

static ART_unsynchronized::Tree tree(loadKey);

// The tree cannot take a duplicate key (its insert assumes distinct keys), so existence is checked first and
// only new keys are copied and inserted. Keys include the NUL terminator, as the README requires.
static inline int art_sync_insert(const char *k, size_t n) {
  Key key;
  key.set(k, n + 1);
  if (tree.lookup(key) != 0) return 0;
  char *copy = keystore_alloc(4 + n + 1);
  uint32_t len = (uint32_t)(n + 1);
  memcpy(copy, &len, 4);
  memcpy(copy + 4, k, n + 1);
  tree.insert(key, reinterpret_cast<TID>(copy));
  ++unique_keys;
  return 1;
}

static inline int art_sync_delete(const char *k, size_t n) {
  Key key;
  key.set(k, n + 1);

  TID tid = tree.lookup(key);
  if (tid == 0) return 0;

  tree.remove(key, tid);

  --unique_keys;
  return 1;
}

static inline int art_sync_search(const char *k, size_t n) {
  Key key;
  key.set(k, n + 1);
  return tree.lookup(key) != 0;
}

#define DS_LABEL "ARTsync"
#define DS_INIT() ((void)0)
#define DS_INSERT(key, len, payload) art_sync_insert((key), (len))
#define DS_SEARCH(key, len, outp) art_sync_search((key), (len))
#define DS_DELETE(key, len) art_sync_delete((key), (len))
#define DS_PRINT_DETAILS() do { \
  printf(INDENT "Type = ARTSynchronized ART_unsynchronized::Tree (single-threaded, Leis et al.): Node4/16/48/256, hybrid prefix\n"); \
  printf(INDENT "allocator = operator new/malloc for nodes; keys copied into a wrapper-owned key store (see wrapper)\n"); \
  printf(INDENT "max inline prefix = %u bytes\n", (unsigned)ART_unsynchronized::maxStoredPrefixLength); \
  printf(INDENT "payload size = 8 bytes (TID = pointer to the stored key)\n"); \
  printf(INDENT "num keys = %" PRIu64 "\n", unique_keys); \
  printf(INDENT "key store = %.3f MiB (wrapper-supplied copies of the keys)\n", keystore_bytes / 1048576.0); \
} while (0)

#include "harness.h"
