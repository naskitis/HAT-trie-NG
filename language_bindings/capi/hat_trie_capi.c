/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_capi.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * This file is part of HAT-trie NG.
 *
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 */

/* Thin opaque-handle shim over the HAT_trie API. No algorithmic code lives here.
 *
 * Thread safety comes from hat_trie_ts (a writer-preferring readers/writers lock): search / get_stats / version run
 * concurrently, insert / update / remove / destroy are exclusive. Compile with -DHAT_CAPI_SINGLE_THREADED to call the
 * plain single-threaded HAT_trie API instead (used for the WebAssembly build, which has no threads; `make` also sets
 * it when you answer "single-threaded", or with THREADING=single). See hat_trie_options.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdlib.h>
#include <string.h>
#include "hat_trie_capi.h"
#include "hat_trie_options.h"

#ifdef HAT_CAPI_SINGLE_THREADED
#  include HAT_TRIE_BASE_HEADER
   typedef HAT_trie hat_impl;
#  define IMPL_INIT    HAT_trie_init
#  define IMPL_DESTROY HAT_trie_destroy
#  define IMPL_INSERT  HAT_trie_insert
#  define IMPL_UPDATE  HAT_trie_update
#  define IMPL_REMOVE  HAT_trie_remove
#  define IMPL_SEARCH  HAT_trie_search
#  define IMPL_STATS   HAT_trie_get_stats
#  define IMPL_VERSION HAT_trie_version
#else
#  include "hat_trie_ts.h"
   typedef HAT_trie_ts hat_impl;
#  define IMPL_INIT    HAT_trie_init_ts
#  define IMPL_DESTROY HAT_trie_destroy_ts
#  define IMPL_INSERT  HAT_trie_insert_ts
#  define IMPL_UPDATE  HAT_trie_update_ts
#  define IMPL_REMOVE  HAT_trie_remove_ts
#  define IMPL_SEARCH  HAT_trie_search_ts
#  define IMPL_STATS   HAT_trie_get_stats_ts
#  define IMPL_VERSION HAT_trie_version_ts
#endif

struct hat_trie { hat_impl impl; };

uint32_t hat_abi_version(void) { return HAT_ABI_VERSION; }

hat_trie *hat_new(uint32_t hash_slots, uint32_t bucket_size_lim)
{
    hat_trie *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    if (!IMPL_INIT(&t->impl, hash_slots ? hash_slots : DEFAULT_HASH_SLOTS,
                                 bucket_size_lim ? bucket_size_lim : DEFAULT_BUCKET_LIM)) {
        free(t);
        return NULL;
    }
    return t;
}

uint64_t hat_free(hat_trie *t)
{
    uint64_t depth;
    if (!t) return 0;
    depth = IMPL_DESTROY(&t->impl);
    free(t);
    return depth;
}

/* Argument checks only: keys are passed through untouched (pointer + length, no terminator needed). A NULL key
 * with len 0 (an empty key from a binding whose empty slice has no address) becomes a pointer to a valid byte. */
static const uint8_t empty_key[1] = {0};
#define KEY_CHECK(t, key, len)                                         \
    if (!(t)) return HAT_EINVAL;                                       \
    if (!(key)) { if (len) return HAT_EINVAL; (key) = empty_key; }     \
    if ((len) > HAT_MAX_KEY_LEN) return HAT_ETOOLONG

int hat_insert(hat_trie *t, const uint8_t *key, size_t len, uint64_t value)
{
    KEY_CHECK(t, key, len);
    return IMPL_INSERT(&t->impl, (unsigned char *)key, (uint32_t)len, (void *)(uintptr_t)value) ? 1 : 0;
}

int hat_update(hat_trie *t, const uint8_t *key, size_t len, uint64_t value)
{
    KEY_CHECK(t, key, len);
    return IMPL_UPDATE(&t->impl, (unsigned char *)key, (uint32_t)len, (void *)(uintptr_t)value) ? 1 : 0;
}

int hat_remove(hat_trie *t, const uint8_t *key, size_t len)
{
    KEY_CHECK(t, key, len);
    return IMPL_REMOVE(&t->impl, (unsigned char *)key, (uint32_t)len) ? 1 : 0;
}

int hat_search(hat_trie *t, const uint8_t *key, size_t len, uint64_t *out_value)
{
    void *p = NULL;
    KEY_CHECK(t, key, len);
    if (!IMPL_SEARCH(&t->impl, (unsigned char *)key, (uint32_t)len, &p)) return 0;
    if (out_value) *out_value = (uint64_t)(uintptr_t)p;
    return 1;
}

static void copy_str(char *dst, size_t cap, const char *src)
{
    if (!src) src = "";
    strncpy(dst, src, cap - 1);
    dst[cap - 1] = '\0';
}

int hat_get_stats(hat_trie *t, hat_stats *out)
{
    stat_report r;
    if (!t || !out) return HAT_EINVAL;
    r = IMPL_STATS(&t->impl);
    memset(out, 0, sizeof *out);
    out->trie_size = r.trie_size;
    out->trie_pack_capacity = r.trie_pack_capacity;
    out->hash_slots = r.hash_slots;
    out->bucket_size_lim = r.bucket_size_lim;
    out->num_buckets = r.num_buckets;
    out->num_tries = r.num_tries;
    out->max_trie_depth = r.max_trie_depth;
    copy_str(out->allocator, sizeof out->allocator, r.allocator);
    copy_str(out->SIMD_details, sizeof out->SIMD_details, r.SIMD_details);
    return 0;
}

size_t hat_version(hat_trie *t, char *buf, size_t cap)
{
    char tmp[VERSION_MSG_BUFFER_SIZE] = {0};
    const char *s;
    size_t n;
    if (!t) return 0;
    s = IMPL_VERSION(&t->impl, tmp);
    if (!s) return 0;
    n = strlen(s);
    if (buf && cap) { size_t c = n < cap - 1 ? n : cap - 1; memcpy(buf, s, c); buf[c] = '\0'; }
    return n;
}
