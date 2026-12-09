/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    nikolas_askitis_hat_trie_ng_ts.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * E-mail:  askitisn@gmail.com
 * GitHub:  https://github.com/naskitis/HAT-trie-NG
 * Website: www.naskitis.com
 *
 * This file is part of HAT-trie NG.
 * 
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * HAT-trie NG is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation, version 3 of the License only.
 *
 * HAT-trie NG is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with HAT-trie NG. If not, see <https://www.gnu.org/licenses/>.
 *
 * Commercial licensing is available for organisations requiring
 * alternative licensing arrangements, including proprietary
 * integration, closed-source modifications and commercial distribution
 * without the obligations of the GPL.
 *
 * Custom development, specialised data-structure variants,
 * performance optimisation and technical consulting may also
 * be available.
 *
 * For commercial licensing and consulting enquiries, please contact:
 * askitisn@gmail.com
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "nikolas_askitis_hat_trie_ng_ts.h"

/* ---------- writer-preferring readers/writers lock ---------- */

#ifdef HAT_TS_USE_RWLOCK

/* glibc: atomic fast path, no mutex or syscall when uncontended. */
static int lock_init(HAT_trie_ts *t)
{
    pthread_rwlockattr_t a;
    int rc;
    if (pthread_rwlockattr_init(&a)) return 0;
    rc = pthread_rwlockattr_setkind_np(&a, PTHREAD_RWLOCK_PREFER_WRITER_NONRECURSIVE_NP);
    if (!rc) rc = pthread_rwlock_init(&t->lock, &a);
    pthread_rwlockattr_destroy(&a);
    return rc == 0;
}

static void lock_destroy(HAT_trie_ts *t) { pthread_rwlock_destroy(&t->lock); }
static inline void rd_lock(HAT_trie_ts *t)   { pthread_rwlock_rdlock(&t->lock); }
static inline void rd_unlock(HAT_trie_ts *t) { pthread_rwlock_unlock(&t->lock); }
static inline void wr_lock(HAT_trie_ts *t)   { pthread_rwlock_wrlock(&t->lock); }
static inline void wr_unlock(HAT_trie_ts *t) { pthread_rwlock_unlock(&t->lock); }

#else /* portable: one mutex + two condition variables */

static int lock_init(HAT_trie_ts *t)
{
    t->active_readers  = 0;
    t->waiting_writers = 0;
    t->writer_active   = 0;
    if (pthread_mutex_init(&t->mtx, NULL)) return 0;
    if (pthread_cond_init(&t->readers_ok, NULL)) {
        pthread_mutex_destroy(&t->mtx);
        return 0;
    }
    if (pthread_cond_init(&t->writer_ok, NULL)) {
        pthread_cond_destroy(&t->readers_ok);
        pthread_mutex_destroy(&t->mtx);
        return 0;
    }
    return 1;
}

static void lock_destroy(HAT_trie_ts *t)
{
    pthread_cond_destroy(&t->readers_ok);
    pthread_cond_destroy(&t->writer_ok);
    pthread_mutex_destroy(&t->mtx);
}

static inline void rd_lock(HAT_trie_ts *t)
{
    pthread_mutex_lock(&t->mtx);
    while (t->writer_active || t->waiting_writers > 0)
        pthread_cond_wait(&t->readers_ok, &t->mtx);
    t->active_readers++;
    pthread_mutex_unlock(&t->mtx);
}

static inline void rd_unlock(HAT_trie_ts *t)
{
    pthread_mutex_lock(&t->mtx);
    if (--t->active_readers == 0 && t->waiting_writers > 0)
        pthread_cond_signal(&t->writer_ok);
    pthread_mutex_unlock(&t->mtx);
}

static inline void wr_lock(HAT_trie_ts *t)
{
    pthread_mutex_lock(&t->mtx);
    t->waiting_writers++;                       /* registered: blocks new readers */
    while (t->writer_active || t->active_readers > 0)
        pthread_cond_wait(&t->writer_ok, &t->mtx);
    t->waiting_writers--;
    t->writer_active = 1;
    pthread_mutex_unlock(&t->mtx);
}

static inline void wr_unlock(HAT_trie_ts *t)
{
    pthread_mutex_lock(&t->mtx);
    t->writer_active = 0;
    if (t->waiting_writers > 0)
        pthread_cond_signal(&t->writer_ok);
    else
        pthread_cond_broadcast(&t->readers_ok);
    pthread_mutex_unlock(&t->mtx);
}

#endif /* HAT_TS_USE_RWLOCK */

/* search, get_stats and version are shared by default. Define HAT_TS_SEARCH_EXCLUSIVE if search
 * ever mutates the trie; the other two then become exclusive as well. */
#ifdef HAT_TS_SEARCH_EXCLUSIVE
  #define SEARCH_LOCK(t)   wr_lock(t)
  #define SEARCH_UNLOCK(t) wr_unlock(t)
#else
  #define SEARCH_LOCK(t)   rd_lock(t)
  #define SEARCH_UNLOCK(t) rd_unlock(t)
#endif

/* update overwrites a payload pointer that is stored unaligned inside a packed
 * bucket, so it is exclusive by default. Define HAT_TS_UPDATE_SHARED only if
 * the payload load (search) and store (update) are made atomic/aligned. */
#ifdef HAT_TS_UPDATE_SHARED
  #define UPDATE_LOCK(t)   rd_lock(t)
  #define UPDATE_UNLOCK(t) rd_unlock(t)
#else
  #define UPDATE_LOCK(t)   wr_lock(t)
  #define UPDATE_UNLOCK(t) wr_unlock(t)
#endif

/* ---------- API ---------- */

/* Returns HAT_trie_init's result (nonzero = success). */
uint32_t HAT_trie_init_ts(HAT_trie_ts *t, uint32_t hash_slots, uint32_t bucket_size_lim)
{
    uint32_t ok;
    if (!lock_init(t)) return 0;
    ok = HAT_trie_init(&t->trie, hash_slots, bucket_size_lim);
    if (!ok) lock_destroy(t);
    return ok;
}

uint64_t HAT_trie_destroy_ts(HAT_trie_ts *t)
{
    uint64_t r;
    wr_lock(t);
    r = HAT_trie_destroy(&t->trie);
    wr_unlock(t);
    lock_destroy(t);
    return r;
}

uint32_t HAT_trie_insert_ts(HAT_trie_ts *t, unsigned char *word, uint32_t len, void *payload)
{
    uint32_t r;
    wr_lock(t);
    r = HAT_trie_insert(&t->trie, word, len, payload);
    wr_unlock(t);
    return r;
}

uint32_t HAT_trie_remove_ts(HAT_trie_ts *t, unsigned char *word, uint32_t len)
{
    uint32_t r;
    wr_lock(t);
    r = HAT_trie_remove(&t->trie, word, len);
    wr_unlock(t);
    return r;
}

uint32_t HAT_trie_update_ts(HAT_trie_ts *t, unsigned char *word, uint32_t len, void *payload)
{
    uint32_t r;
    UPDATE_LOCK(t);
    r = HAT_trie_update(&t->trie, word, len, payload);
    UPDATE_UNLOCK(t);
    return r;
}

uint32_t HAT_trie_search_ts(HAT_trie_ts *t, unsigned char *word, uint32_t len, void **out)
{
    uint32_t r;
    SEARCH_LOCK(t);
    r = HAT_trie_search(&t->trie, word, len, out);
    SEARCH_UNLOCK(t);
    return r;
}

stat_report HAT_trie_get_stats_ts(HAT_trie_ts *t)
{
    stat_report s;
    SEARCH_LOCK(t);
    s = HAT_trie_get_stats(&t->trie);
    SEARCH_UNLOCK(t);
    return s;
}

const char *HAT_trie_version_ts(HAT_trie_ts *t, char *buffer)
{
    const char *r;
    SEARCH_LOCK(t);
    r = HAT_trie_version(&t->trie, buffer);
    SEARCH_UNLOCK(t);
    return r;
}
