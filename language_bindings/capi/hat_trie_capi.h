/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_capi.h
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
 * hat_trie_capi.h - stable, FFI-friendly C API for the HAT-trie NG.
 *
 * This is the ONLY header language bindings should read. It needs nothing but
 * stddef/stdint, so cffi / PHP FFI / bindgen / jextract / cgo can parse it as-is.
 *
 *   hat_new       <- HAT_trie_init (+ allocates the handle); returns NULL if init returns false
 *   hat_free      <- HAT_trie_destroy (+ frees the handle), returns max trie depth
 *   hat_insert / hat_update / hat_remove / hat_search
 *   hat_get_stats <- HAT_trie_get_stats
 *   hat_version   <- HAT_trie_version
 *
 * Keys are C strings: bytes with no NUL inside (the NUL byte is the trie's end-of-string marker), passed as
 * (pointer, length) exactly like HAT_trie_insert/search/update/remove take them. The trie indexes the first `len`
 * bytes and does not read the terminator, so a buffer without one is fine, and a shorter `len` indexes a prefix
 * ("apple\n" with len 5 is the key "apple"). The trie works on raw bytes (0-255) and does not care about the text
 * encoding; nothing here copies or inspects keys. The caller supplies the correct key and length.
 *
 * Payloads are opaque 8-byte words: the library stores 8 bytes after each key and hands them back
 * unchanged, so the same uint64_t can be a pointer to caller-managed memory, an integer, or an 8-byte
 * string (the bytes' in-memory order is the machine's native byte order). The caller decides.
 *
 * Thread safety: a handle may be shared by any number of threads (it is a readers/writers lock inside; see
 * hat_trie_ts.h). hat_search / hat_get_stats / hat_version run concurrently; hat_insert / hat_update / hat_remove /
 * hat_free are exclusive, and a pending exclusive call blocks new searches. The one rule: never call hat_free while
 * another thread may still be using the handle, and do not use the handle after hat_free. (Build with
 * -DHAT_CAPI_SINGLE_THREADED, or `make THREADING=single`, to get the lock-free single-threaded behaviour, where a handle
 * must never be used by two threads at the same time.)
 */
#ifndef HAT_TRIE_CAPI_H
#define HAT_TRIE_CAPI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  define HAT_API __declspec(dllexport)
#else
#  define HAT_API __attribute__((visibility("default")))
#endif

#define HAT_ABI_VERSION 1u
#define HAT_MAX_KEY_LEN 32767u

typedef struct hat_trie hat_trie;

enum {
    HAT_ENOMEM   = -1,
    HAT_EINVAL   = -2,   /* NULL handle, or NULL key with len > 0 */
    HAT_ETOOLONG = -3    /* key longer than HAT_MAX_KEY_LEN */
};

/* Flat mirror of stat_report (integers widened to u64, strings copied). */
typedef struct hat_stats {
    uint64_t trie_size, trie_pack_capacity, hash_slots, bucket_size_lim, num_buckets, num_tries, max_trie_depth;
    char allocator[64];
    char SIMD_details[128];
} hat_stats;

HAT_API uint32_t  hat_abi_version(void);

/* 0 for either argument selects the library default. Returns NULL if HAT_trie_init returns false. */
HAT_API hat_trie *hat_new(uint32_t hash_slots, uint32_t bucket_size_lim);
/* Destroys the trie and returns its max trie depth (as HAT_trie_destroy does). NULL is a no-op returning 0. */
HAT_API uint64_t  hat_free(hat_trie *t);

/* 1 = true, 0 = false (insert: key already existed; update/remove: key not found), <0 = error. */
HAT_API int hat_insert(hat_trie *t, const uint8_t *key, size_t len, uint64_t value);
HAT_API int hat_update(hat_trie *t, const uint8_t *key, size_t len, uint64_t value);
HAT_API int hat_remove(hat_trie *t, const uint8_t *key, size_t len);
/* 1 = found (*out_value set), 0 = not found, <0 = error. */
HAT_API int hat_search(hat_trie *t, const uint8_t *key, size_t len, uint64_t *out_value);

HAT_API int    hat_get_stats(hat_trie *t, hat_stats *out);
/* Copies the version string into buf (NUL-terminated if cap > 0); returns its full length. */
HAT_API size_t hat_version(hat_trie *t, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
#endif
