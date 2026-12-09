/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    nikolas_askitis_hat_trie_ng_ts.h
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
 * 
 * 
 * 
 * ---------------------------------------------------------------------------------------------------
 * nikolas_askitis_hat_trie_ng_ts.h - thread-safe (_ts) wrapper over the single-threaded HAT_trie API.
 *
 * A writer-preferring readers/writers lock:
 *
 *   shared (run concurrently):  search, get_stats, version
 *   exclusive (one at a time):  insert, update, remove, destroy
 *
 * Policy:
 *   - A new shared call blocks while an exclusive call is active OR waiting.
 *   - An exclusive call registers immediately, then waits for the active shared calls to drain
 *     and for any other exclusive call to finish.
 *
 * Lock implementation (chosen at compile time):
 *   - glibc (Linux):  pthread_rwlock_t with PTHREAD_RWLOCK_PREFER_WRITER_NONRECURSIVE_NP.
 *   - everything else (macOS, musl, ...): one pthread mutex + two condition variables.
 *   Define HAT_TS_PORTABLE_LOCK to force the mutex/condvar version on glibc. The macro changes the
 *   layout of HAT_trie_ts, so define it for every translation unit that includes this header.
 *
 * update is exclusive because it overwrites a payload that is stored unaligned inside a packed bucket,
 * so a concurrent search could otherwise read a torn value. Define HAT_TS_UPDATE_SHARED only if the
 * payload load/store has been made atomic and aligned. Define HAT_TS_SEARCH_EXCLUSIVE if search ever
 * starts to mutate the trie (for example a move-to-front on hit); get_stats and version then become
 * exclusive too.
 *
 * HAT_trie_init_ts() must complete before the trie is shared with other threads. HAT_trie_destroy_ts() must
 * be called only after every other thread has finished using the trie.
 */

#ifndef HAT_TRIE_TS_H
#define HAT_TRIE_TS_H

#include <pthread.h>

/* Name of the single-threaded header this wrapper sits on. Override with -DHAT_TRIE_BASE_HEADER='"other.h"'. */
#ifndef HAT_TRIE_BASE_HEADER
#define HAT_TRIE_BASE_HEADER "nikolas_askitis_hat_trie_ng.h"
#endif
#include HAT_TRIE_BASE_HEADER

/* __GLIBC__ is defined by the system headers pulled in by <pthread.h> above. */
#if defined(__GLIBC__) && !defined(HAT_TS_PORTABLE_LOCK)
  #define HAT_TS_USE_RWLOCK 1
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HAT_trie_ts {
    HAT_trie        trie;
#ifdef HAT_TS_USE_RWLOCK
    pthread_rwlock_t lock;
#else
    pthread_mutex_t mtx;
    pthread_cond_t  readers_ok;      /* shared calls wait here    */
    pthread_cond_t  writer_ok;       /* exclusive calls wait here */
    uint32_t        active_readers;
    uint32_t        waiting_writers;
    int             writer_active;
#endif
} HAT_trie_ts;

/* Returns HAT_trie_init's result (nonzero = success). On failure nothing is left allocated. */
uint32_t    HAT_trie_init_ts(HAT_trie_ts *, uint32_t hash_slots, uint32_t bucket_size_lim);
uint64_t    HAT_trie_destroy_ts(HAT_trie_ts *);
uint32_t    HAT_trie_insert_ts(HAT_trie_ts *, unsigned char *word, uint32_t word_length, void *payload);
uint32_t    HAT_trie_update_ts(HAT_trie_ts *, unsigned char *word, uint32_t word_length, void *payload);
uint32_t    HAT_trie_remove_ts(HAT_trie_ts *, unsigned char *word, uint32_t word_length);
uint32_t    HAT_trie_search_ts(HAT_trie_ts *, unsigned char *word, uint32_t word_length, void **payload_retrieved);
stat_report HAT_trie_get_stats_ts(HAT_trie_ts *);
const char *HAT_trie_version_ts(HAT_trie_ts *, char *buffer);

#ifdef __cplusplus
}
#endif

#endif /* HAT_TRIE_TS_H */
