/* 
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    test_ts.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * This file is part of HAT-trie NG.
 *
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 * 
 * Concurrent stress test for the _ts wrapper. Build/run under TSan: make test
 *
 * Writers each own a disjoint key set: insert all -> update odd keys -> remove
 * keys with k % 4 == 0. Readers hammer random keys concurrently and require
 * that any value they see is one of the two values ever stored for that key.
 * Return codes are not interpreted; only the retrieved payload is checked.
 *
 * ADAPT: payload encoding (V1/V2) if your API treats payloads differently.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <pthread.h>
#include "nikolas_askitis_hat_trie_ng_ts.h"

#define NWRITERS 4
#define NREADERS 4
#define KEYS     20000u

static HAT_trie_ts T;
static int writers_done;
static unsigned long reader_errors[NREADERS];

#define V1(t, k) ((void *)(uintptr_t)(16u * ((uintptr_t)(t) * KEYS + (k) + 1)))
#define V2(t, k) ((void *)((uintptr_t)V1(t, k) + 8))

static uint32_t mkkey(char *buf, size_t n, unsigned t, unsigned k)
{
    return (uint32_t)snprintf(buf, n, "t%u_key_%u", t, k);
}

static void *writer(void *arg)
{
    unsigned t = (unsigned)(uintptr_t)arg, k;
    char key[64];
    uint32_t len;

    for (k = 0; k < KEYS; k++) {
        len = mkkey(key, sizeof key, t, k);
        HAT_trie_insert_ts(&T, (unsigned char *)key, len, V1(t, k));
    }
    for (k = 1; k < KEYS; k += 2) {
        len = mkkey(key, sizeof key, t, k);
        HAT_trie_update_ts(&T, (unsigned char *)key, len, V2(t, k));
    }
    for (k = 0; k < KEYS; k += 4) {
        len = mkkey(key, sizeof key, t, k);
        HAT_trie_remove_ts(&T, (unsigned char *)key, len);
    }
    return NULL;
}

static void *reader(void *arg)
{
    unsigned id = (unsigned)(uintptr_t)arg;
    uint64_t x = 88172645463325252ULL + id;
    char key[64];

    while (!__atomic_load_n(&writers_done, __ATOMIC_ACQUIRE)) {
        unsigned t, k;
        uint32_t len;
        void *out = NULL;
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        t = (unsigned)(x % NWRITERS);
        k = (unsigned)((x >> 20) % KEYS);
        len = mkkey(key, sizeof key, t, k);
        HAT_trie_search_ts(&T, (unsigned char *)key, len, &out);
        if (out != NULL && out != V1(t, k) && out != V2(t, k))
            reader_errors[id]++;
    }
    return NULL;
}

int main(void)
{
    pthread_t w[NWRITERS], r[NREADERS];
    unsigned long bad = 0;
    unsigned t, k, i;
    char key[64];

    if (!HAT_trie_init_ts(&T, DEFAULT_HASH_SLOTS, DEFAULT_BUCKET_LIM)) {
        fputs("FAIL: HAT_trie_init_ts\n", stderr);
        return 2;
    }

    for (i = 0; i < NREADERS; i++) pthread_create(&r[i], NULL, reader, (void *)(uintptr_t)i);
    for (i = 0; i < NWRITERS; i++) pthread_create(&w[i], NULL, writer, (void *)(uintptr_t)i);
    for (i = 0; i < NWRITERS; i++) pthread_join(w[i], NULL);
    __atomic_store_n(&writers_done, 1, __ATOMIC_RELEASE);
    for (i = 0; i < NREADERS; i++) pthread_join(r[i], NULL);
    for (i = 0; i < NREADERS; i++) bad += reader_errors[i];

    /* single-threaded final verification */
    for (t = 0; t < NWRITERS; t++) {
        for (k = 0; k < KEYS; k++) {
            void *out = NULL;
            void *want = (k % 4 == 0) ? NULL : (k & 1) ? V2(t, k) : V1(t, k);
            uint32_t len = mkkey(key, sizeof key, t, k);
            HAT_trie_search_ts(&T, (unsigned char *)key, len, &out);
            if (out != want) bad++;
        }
    }

    HAT_trie_destroy_ts(&T);
    printf(bad ? "FAIL: %lu bad results\n" : "PASS\n", bad);
    return bad ? 1 : 0;
}
