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

// unodb_bench.cpp - benchmark wrapper for UnoDB (unodb-dev/unodb), single-threaded unodb::db with variable-length
// keys (unodb::key_view) and a native 64-bit payload (C++20, Apache-2.0). Same harness as the others.
#include "unodb/art.hpp"
#include "unodb/art_common.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>

// unodb::key_view is a span of bytes that the tree treats as an already binary-comparable key. Keys are passed
// raw, WITH the NUL terminator (len + 1), so no key is a prefix of another, as in the other wrappers.
// unodb::key_encoder is deliberately not used: it truncates text to key_encoder::maxlen and pads it, which
// would alter long keys. The tree copies every key it stores; the payload is stored as a uint64_t.
using unodb_tree = unodb::db<unodb::key_view, std::uint64_t>;

static unodb_tree *tree;                       // allocated once and never freed, like the other wrappers' trees
static uint64_t unique_keys = 0;

static inline unodb::key_view unodb_key(const char *k, size_t n) {
  return unodb::key_view{reinterpret_cast<const std::byte *>(k), n + 1};
}

static inline int unodb_insert(const char *k, size_t n, void *payload) {
  if (!tree->insert(unodb_key(k, n), static_cast<std::uint64_t>(reinterpret_cast<uintptr_t>(payload)))) return 0;
  ++unique_keys;
  return 1;
}

static inline int unodb_search(const char *k, size_t n, void **out) {
  const auto r = tree->get(unodb_key(k, n));
  if (!r) return 0;
  if (out) *reinterpret_cast<uintptr_t *>(out) = static_cast<uintptr_t>(*r);
  return 1;
}

static inline int unodb_delete(const char *k, size_t n) {
  if (!tree->remove(unodb_key(k, n))) return 0;
  --unique_keys;
  return 1;
}

#define DS_LABEL "unodb"
#define DS_INIT() (tree = new unodb_tree())
#define DS_INSERT(key, len, payload) unodb_insert((key), (len), (payload))
#define DS_SEARCH(key, len, outp) unodb_search((key), (len), (outp))
#define DS_DELETE(key, len) unodb_delete((key), (len))
#define DS_PRINT_DETAILS() do { \
  printf(INDENT "Type = UnoDB unodb::db<key_view, uint64_t> (single-threaded): Node4/16/48/256, pessimistic prefix, single-value leaves\n"); \
  printf(INDENT "allocator = operator new/malloc (one allocation per node and per leaf)\n"); \
  printf(INDENT "max inline prefix = 7 bytes\n"); \
  printf(INDENT "payload size = 8 bytes (uint64_t stored in the leaf)\n"); \
  printf(INDENT "num keys = %" PRIu64 "\n", unique_keys); \
} while (0)

#include "harness.h"
