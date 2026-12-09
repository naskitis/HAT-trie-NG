/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    test_threads.c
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
 * Multi-threaded stress test for the C API (hat_trie_capi.h), the layer every binding goes through.
 *   make test-threads          plain build
 *   make test-threads-tsan     ThreadSanitizer build (reports any data race the locking lets through)
 *
 * Phase 1  (owned keys)   NWRITERS threads each own a disjoint key set: insert all -> update odd keys -> remove k%4==0,
 *                         asserting the return code of every call, while NREADERS threads search random keys and a
 *                         monitor thread calls hat_get_stats / hat_version. A reader may only ever see "absent",
 *                         the first value or the second value of a key, never anything else (no torn payloads).
 * Phase 2  (shared keys)  NCHURN threads insert / update / remove / search the same 64 keys at random (contended
 *                         exclusive calls and searches), with the same value invariant.
 * Phase 3  (verify)       single-threaded check of the final state of phase 1.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "hat_trie_capi.h"

#define NWRITERS 4
#define NREADERS 4
#define NCHURN   8
#define KEYS     20000u
#define SHARED   64u
#define CHURN_OPS 60000u

static hat_trie *T;
static int writers_done;
static unsigned long errors;

#define V1(t, k) (16ull * ((uint64_t)(t) * KEYS + (k) + 1))
#define V2(t, k) (V1(t, k) + 8)
#define FAIL(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); __atomic_fetch_add(&errors, 1, __ATOMIC_RELAXED); } while (0)

/* Keys of varying length (1..~48 bytes) so buckets hold mixed-length strings. */
static size_t mkkey(char *buf, size_t n, unsigned t, unsigned k)
{
    int len = snprintf(buf, n, "t%u/%u", t, k);
    unsigned pad = (k * 7u + t) % 24u;
    while (pad-- && (size_t)len + 1 < n) buf[len++] = (char)('a' + (pad % 26));
    buf[len] = '\0';
    return (size_t)len;
}

static uint64_t rng_next(uint64_t *x) { *x ^= *x << 13; *x ^= *x >> 7; *x ^= *x << 17; return *x; }

static void *writer(void *arg)
{
    unsigned t = (unsigned)(uintptr_t)arg, k;
    char key[96];
    size_t len;
    for (k = 0; k < KEYS; k++) {
        len = mkkey(key, sizeof key, t, k);
        if (hat_insert(T, (const uint8_t *)key, len, V1(t, k)) != 1) FAIL("insert t%u k%u", t, k);
    }
    for (k = 1; k < KEYS; k += 2) {
        len = mkkey(key, sizeof key, t, k);
        if (hat_update(T, (const uint8_t *)key, len, V2(t, k)) != 1) FAIL("update t%u k%u", t, k);
    }
    for (k = 0; k < KEYS; k += 4) {
        len = mkkey(key, sizeof key, t, k);
        if (hat_remove(T, (const uint8_t *)key, len) != 1) FAIL("remove t%u k%u", t, k);
    }
    return NULL;
}

static void *reader(void *arg)
{
    uint64_t x = 88172645463325252ULL + (uint64_t)(uintptr_t)arg;
    char key[96];
    while (!__atomic_load_n(&writers_done, __ATOMIC_ACQUIRE)) {
        unsigned t = (unsigned)(rng_next(&x) % NWRITERS), k = (unsigned)((x >> 20) % KEYS);
        size_t len = mkkey(key, sizeof key, t, k);
        uint64_t v = 0;
        int rc = hat_search(T, (const uint8_t *)key, len, &v);
        if (rc < 0) FAIL("search rc %d", rc);
        else if (rc == 1 && v != V1(t, k) && v != V2(t, k)) FAIL("torn/garbage value %llu for t%u k%u", (unsigned long long)v, t, k);
    }
    return NULL;
}

static void *monitor(void *arg)
{
    char ver[256];
    hat_stats st;
    (void)arg;
    while (!__atomic_load_n(&writers_done, __ATOMIC_ACQUIRE)) {
        if (hat_get_stats(T, &st) != 0) FAIL("get_stats");
        if (hat_version(T, ver, sizeof ver) == 0) FAIL("version");
    }
    return NULL;
}

static void *churn(void *arg)
{
    uint64_t x = 0x9E3779B97F4A7C15ULL + (uint64_t)(uintptr_t)arg * 7919u;
    char key[32];
    unsigned i;
    for (i = 0; i < CHURN_OPS; i++) {
        unsigned k = (unsigned)(rng_next(&x) % SHARED), op = (unsigned)((x >> 33) % 4);
        size_t len = (size_t)snprintf(key, sizeof key, "shared-%u", k);
        uint64_t a = 16ull * (k + 1), b = a + 8, v = 0;
        int rc;
        switch (op) {
        case 0: rc = hat_insert(T, (const uint8_t *)key, len, a); break;
        case 1: rc = hat_update(T, (const uint8_t *)key, len, b); break;
        case 2: rc = hat_remove(T, (const uint8_t *)key, len); break;
        default:
            rc = hat_search(T, (const uint8_t *)key, len, &v);
            if (rc == 1 && v != a && v != b) FAIL("churn: bad value %llu for shared-%u", (unsigned long long)v, k);
        }
        if (rc < 0) FAIL("churn op %u rc %d", op, rc);
    }
    return NULL;
}

int main(void)
{
    pthread_t w[NWRITERS], r[NREADERS], m, c[NCHURN];
    unsigned i, t, k;
    char key[96];

    T = hat_new(0, 0);
    if (!T) { fprintf(stderr, "hat_new failed\n"); return 2; }

    /* phase 1 */
    for (i = 0; i < NREADERS; i++) pthread_create(&r[i], NULL, reader, (void *)(uintptr_t)(i + 1));
    pthread_create(&m, NULL, monitor, NULL);
    for (i = 0; i < NWRITERS; i++) pthread_create(&w[i], NULL, writer, (void *)(uintptr_t)i);
    for (i = 0; i < NWRITERS; i++) pthread_join(w[i], NULL);
    __atomic_store_n(&writers_done, 1, __ATOMIC_RELEASE);
    for (i = 0; i < NREADERS; i++) pthread_join(r[i], NULL);
    pthread_join(m, NULL);

    /* phase 2 */
    for (i = 0; i < NCHURN; i++) pthread_create(&c[i], NULL, churn, (void *)(uintptr_t)(i + 1));
    for (i = 0; i < NCHURN; i++) pthread_join(c[i], NULL);

    /* phase 3 */
    for (t = 0; t < NWRITERS; t++)
        for (k = 0; k < KEYS; k++) {
            uint64_t v = 0;
            size_t len = mkkey(key, sizeof key, t, k);
            int rc = hat_search(T, (const uint8_t *)key, len, &v);
            if (k % 4 == 0) { if (rc != 0) FAIL("final: t%u k%u should be removed", t, k); }
            else {
                uint64_t want = (k & 1) ? V2(t, k) : V1(t, k);
                if (rc != 1 || v != want) FAIL("final: t%u k%u rc %d value %llu", t, k, rc, (unsigned long long)v);
            }
        }

    hat_free(T);
    if (errors) { printf("FAIL: %lu errors\n", errors); return 1; }
    puts("threads: OK");
    return 0;
}
