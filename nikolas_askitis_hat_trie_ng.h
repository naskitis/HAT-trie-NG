/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    nikolas_askitis_hat_trie_ng.h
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

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <inttypes.h>
#include <time.h>
#include <stdbool.h>
#include <stddef.h>
#include <errno.h>
#include <sys/mman.h>

#if defined(__GLIBC__)
  #include <malloc.h>
  #define release_free_memory() malloc_trim(0)
#elif defined(__APPLE__)
  #include <stdio.h>
  #include <malloc/malloc.h>
  #define release_free_memory() ((void)malloc_zone_pressure_relief(NULL, 0))
#else
  #include <stdio.h>
  #define release_free_memory() ((void)0)
#endif

#if defined(__APPLE__)
  #define RSS_TO_KB(x) ((x) / 1024)
#else
  #define RSS_TO_KB(x) (x)
#endif

#if defined(__GNUC__) || defined(__clang__)
  #define PREFETCH(p) __builtin_prefetch(p)
#else
  #define PREFETCH(p) ((void)0)   /* or _mm_prefetch((const char *)(p), _MM_HINT_T0) on x86 */
#endif

#define MIN_HASH_SLOTS 2
#define MAX_HASH_SLOTS 262144
#define MAX_BUCKET_LIM 131000
#define MIN_BUCKET_LIM 2
#define DEFAULT_HASH_SLOTS 512
#define DEFAULT_BUCKET_LIM 8192
#define BAD_INPUT "Unable to open input file"
#define TO_MiB 1048576.0
#define false 0
#define true 1
#define TAG_MASK ((uintptr_t)1)
#define TAG_IMM ((uintptr_t)1)
#define IMM_MAX ((uint64_t)(UINTPTR_MAX >> 1))
#define PAYLOAD_SIZE_BYTES sizeof(void *)
#define INIT_TRIE_PACK_CAPACITY 1024
#define TRIE_PACK_CAPACITY_GROWTH 1024
#define MAX_STR_LEN 32767
#define SKIP_QUERY MAX_STR_LEN + 1
#define MIN_RANGE 1
#define MAX_RANGE 255
#define VERSION_MSG_BUFFER_SIZE 4096
#define HS_K0 0x9E3779B97F4A7C15ULL
#define HS_K1 0x9FB21C651E98DF25ULL
#define HS_K2 0xD6E8FEB86659FD93ULL
#define ROTL64(x, r) (((x) << (r)) | ((x) >> (64 - (r))))

#define TRIE_SIZE (((MAX_RANGE + 1) * sizeof(void *)) + PAYLOAD_SIZE_BYTES)
#define STR_CONSUME_FLAG_TRIE (MIN_RANGE - 1)
#define TRIE_PAYLOAD_OFFSET (MAX_RANGE + 1)
#define HASH_K          0x9E3779B97F4A7C15ULL
#define HASH_SAMPLE_MIN 1024   // must satisfy HASH_SAMPLE_MIN >= 2*HASH_EDGE + 32*HASH_SAMPLES
#define HASH_EDGE       64     // bytes hashed at each end, multiple of 32
#define HASH_SAMPLES    16     // strided 32-byte blocks, any integer >= 1
#define HS_INC HASH_K

#define HS_INIT_KEYS { 0x165667B19E3779F9ULL, 0xC2B2AE3D27D4EB4FULL, \
                       0x27D4EB2F165667C5ULL, 0x85EBCA77C2B2AE63ULL }

_Static_assert(HASH_SAMPLE_MIN >= 2 * HASH_EDGE + 32 * HASH_SAMPLES,
               "HASH_SAMPLE_MIN too small for HASH_EDGE/HASH_SAMPLES");
_Static_assert(HASH_EDGE % 32 == 0 && HASH_EDGE >= 32, "HASH_EDGE: multiple of 32");
_Static_assert(sizeof(uintptr_t) >= 8, "need 64-bit pointers to hold a uint64_t value plus a tag bit");

typedef struct stat_report {
    uint32_t trie_size;
    uint32_t trie_pack_capacity;
    uint32_t hash_slots;
    uint32_t bucket_size_lim;
    uint32_t num_buckets;
    uint32_t num_tries;
    uint32_t max_trie_depth;
    const char *allocator;
    const char *SIMD_details;
} stat_report;

typedef struct HAT_trie {
  unsigned char *trie_pack;
  uint32_t NUM_TRIES;
  uint32_t TRIE_PACK_CAPACITY;
  uint32_t BUCKET_SIZE_LIM;
  uint32_t HASH_SLOTS;
} HAT_trie;

uint64_t HAT_trie_destroy(HAT_trie *);
uint32_t HAT_trie_remove(HAT_trie *, unsigned char *word, uint32_t word_length);
uint32_t HAT_trie_update(HAT_trie *, unsigned char *word, uint32_t word_length, void *payload);
uint32_t HAT_trie_insert(HAT_trie *, unsigned char *word, uint32_t word_length, void *payload);
uint32_t HAT_trie_search(HAT_trie *, unsigned char *word, uint32_t word_length, void **payload_retrieved);
stat_report HAT_trie_get_stats(HAT_trie *);
uint32_t HAT_trie_init(HAT_trie *, uint32_t hash_slots, uint32_t bucket_size_lim);
const char *HAT_trie_version(HAT_trie *, char* buffer);
