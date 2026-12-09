/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_wasm.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * This file is part of HAT-trie NG.
 *
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 */

/*
 * WebAssembly glue. The JS wrapper talks to the module through these functions only, and they use
 * nothing but 32-bit integers (addresses/lengths) and uint64_t (payloads, which JS sees as BigInt),
 * so the JS side never has to care whether the module was built as wasm32 or wasm64 (MEMORY64).
 * Addresses are offsets into the module's linear memory (up to 4 GiB).
 */
#include <stdlib.h>
#include "hat_trie_capi.h"

#ifdef __EMSCRIPTEN__
#  include <emscripten.h>
#  define HATW EMSCRIPTEN_KEEPALIVE
#else
#  define HATW __attribute__((used, visibility("default")))
#endif

/* The JS side only handles 32-bit addresses. In a true wasm64 build a pointer can exceed 4 GiB: refuse it (return 0). */
static uint32_t addr32(void *p, void (*release)(void *))
{
    if ((uintptr_t)p > 0xFFFFFFFFu) { if (release) release(p); return 0; }
    return (uint32_t)(uintptr_t)p;
}
static void release_trie(void *p) { hat_free((hat_trie *)p); }
#define ADDR(x) ((uint32_t)(uintptr_t)(x))
#define PTR(T, a) ((T *)(uintptr_t)(a))

HATW uint32_t hatw_abi_version(void) { return hat_abi_version(); }
HATW uint32_t hatw_stats_size(void)  { return (uint32_t)sizeof(hat_stats); }

HATW uint32_t hatw_malloc(uint32_t n) { return addr32(malloc(n ? n : 1), free); }
HATW void     hatw_free(uint32_t p)   { free(PTR(void, p)); }

HATW uint32_t hatw_new(uint32_t hash_slots, uint32_t bucket_size_lim) { return addr32(hat_new(hash_slots, bucket_size_lim), release_trie); }
HATW uint64_t hatw_destroy(uint32_t h) { return hat_free(PTR(hat_trie, h)); }

HATW int32_t hatw_insert(uint32_t h, uint32_t key, uint32_t len, uint64_t payload) { return hat_insert(PTR(hat_trie, h), PTR(const uint8_t, key), len, payload); }
HATW int32_t hatw_update(uint32_t h, uint32_t key, uint32_t len, uint64_t payload) { return hat_update(PTR(hat_trie, h), PTR(const uint8_t, key), len, payload); }
HATW int32_t hatw_remove(uint32_t h, uint32_t key, uint32_t len) { return hat_remove(PTR(hat_trie, h), PTR(const uint8_t, key), len); }
/* On a hit, writes the 8-byte payload to out (little-endian, as wasm memory is). */
HATW int32_t hatw_search(uint32_t h, uint32_t key, uint32_t len, uint32_t out) { return hat_search(PTR(hat_trie, h), PTR(const uint8_t, key), len, PTR(uint64_t, out)); }

HATW int32_t  hatw_get_stats(uint32_t h, uint32_t out) { return hat_get_stats(PTR(hat_trie, h), PTR(hat_stats, out)); }
HATW uint32_t hatw_version(uint32_t h, uint32_t buf, uint32_t cap) { return (uint32_t)hat_version(PTR(hat_trie, h), PTR(char, buf), cap); }
