/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    nikolas_askitis_hat_trie_ng.c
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

#include "nikolas_askitis_hat_trie_ng.h"

static inline bool is_it_a_trie(const void *p)
{
  return ((uintptr_t)p & TAG_IMM) != 0;
}

static inline uint64_t get_trie_offset_from_pointer(const void *p)
{
  return (uint64_t)((uintptr_t)p >> 1);
}

static inline unsigned char *set_trie_offset_as_pointer(uint64_t v)
{
  return (unsigned char *)(void *)(((uintptr_t)v << 1) | TAG_IMM);
}

#if defined(__AVX2__)
  #include <immintrin.h>
  #define MEM_EQ_SIMD 1
  static inline int eq16(const uint8_t *a, const uint8_t *b)
  {
    __m128i x = _mm_loadu_si128((const __m128i *)a);
    __m128i y = _mm_loadu_si128((const __m128i *)b);
    return _mm_movemask_epi8(_mm_cmpeq_epi8(x, y)) == 0xFFFF;
  }
  static inline int eq32(const uint8_t *a, const uint8_t *b)
  {
    __m256i x = _mm256_loadu_si256((const __m256i *)a);
    __m256i y = _mm256_loadu_si256((const __m256i *)b);
    return (uint32_t)_mm256_movemask_epi8(_mm256_cmpeq_epi8(x, y)) == 0xFFFFFFFFu;
  }
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
  #include <emmintrin.h>
  #define MEM_EQ_SIMD 1
  static inline int eq16(const uint8_t *a, const uint8_t *b)
  {
    __m128i x = _mm_loadu_si128((const __m128i *)a);
    __m128i y = _mm_loadu_si128((const __m128i *)b);
    return _mm_movemask_epi8(_mm_cmpeq_epi8(x, y)) == 0xFFFF;
  }
  static inline int eq32(const uint8_t *a, const uint8_t *b)
  {
    __m128i c0 = _mm_cmpeq_epi8(_mm_loadu_si128((const __m128i *)a),
                                _mm_loadu_si128((const __m128i *)b));
    __m128i c1 = _mm_cmpeq_epi8(_mm_loadu_si128((const __m128i *)(a + 16)),
                                _mm_loadu_si128((const __m128i *)(b + 16)));
    return _mm_movemask_epi8(_mm_and_si128(c0, c1)) == 0xFFFF;
  }
#elif (defined(__aarch64__) && defined(__ARM_NEON)) || defined(_M_ARM64)
  #include <arm_neon.h>
  #define MEM_EQ_SIMD 1
  static inline int eq16(const uint8_t *a, const uint8_t *b)
  {
    return vminvq_u8(vceqq_u8(vld1q_u8(a), vld1q_u8(b))) == 0xFF;
  }
  static inline int eq32(const uint8_t *a, const uint8_t *b)
  {
    uint8x16_t c0 = vceqq_u8(vld1q_u8(a),      vld1q_u8(b));
    uint8x16_t c1 = vceqq_u8(vld1q_u8(a + 16), vld1q_u8(b + 16));
    return vminvq_u8(vandq_u8(c0, c1)) == 0xFF;
  }
#endif

static inline int mem_eq(const uint8_t *a, const uint8_t *b, size_t n)
{
#ifdef MEM_EQ_SIMD
  if (n >= 32)
  {
    while (n > 32)
    {
      if (!eq32(a, b))
        return 0;
      a += 32;
      b += 32;
      n -= 32;
    }
    return eq32(a + n - 32, b + n - 32);
  }
  if (n >= 16)
    return eq16(a, b) && eq16(a + n - 16, b + n - 16);
  if (n >= 8)
  {
    uint64_t p, q, r, s;
    memcpy(&p, a, 8);
    memcpy(&q, b, 8);
    memcpy(&r, a + n - 8, 8);
    memcpy(&s, b + n - 8, 8);
    return ((p ^ q) | (r ^ s)) == 0;
  }
#else
  if (n >= 8)
  {
    uint64_t x, y;
    while (n > 8)
    {
      memcpy(&x, a, 8);
      memcpy(&y, b, 8);
      if (x != y)
        return 0;
      a += 8;
      b += 8;
      n -= 8;
    }
    memcpy(&x, a + n - 8, 8);
    memcpy(&y, b + n - 8, 8);
    return x == y;
  }
#endif
  if (n >= 4)
  {
    uint32_t p, q, r, s;
    memcpy(&p, a, 4);
    memcpy(&q, b, 4);
    memcpy(&r, a + n - 4, 4);
    memcpy(&s, b + n - 4, 4);
    return ((p ^ q) | (r ^ s)) == 0;
  }
  if (n)
    return a[0] == b[0] && a[n >> 1] == b[n >> 1] && a[n - 1] == b[n - 1];
  return 1;
}

#if defined(HASH_FORCE_SCALAR)
  /* scalar backend only (used for cross-checking) */
#elif defined(__AVX2__)
  #include <immintrin.h>
  #define HASH_SIMD_AVX2 1
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
  #include <emmintrin.h>
  #define HASH_SIMD_SSE2 1
#elif (defined(__aarch64__) && defined(__ARM_NEON)) || defined(_M_ARM64)
  #include <arm_neon.h>
  #define HASH_SIMD_NEON 1
#endif
 
#if defined(HASH_SIMD_AVX2)
 
typedef struct { __m256i acc, key; } hstate;
 
static inline void hs_init(hstate *h, uint64_t s)
{
  uint64_t k[4] = HS_INIT_KEYS;
  h->acc = _mm256_xor_si256(_mm256_set1_epi64x((long long)s),
             _mm256_set_epi64x((long long)0x8EBC6AF09C88C6E3ULL,
                               (long long)0xE7037ED1A0B428DBULL,
                               (long long)0xA0761D6478BD642FULL, 0));
  h->key = _mm256_loadu_si256((const __m256i *)k);
}

static inline void hs_block(hstate *h, const uint8_t *p)
{
  __m256i d    = _mm256_loadu_si256((const __m256i *)p);
  __m256i x    = _mm256_xor_si256(d, h->key);
  __m256i prod = _mm256_mul_epu32(x, _mm256_srli_epi64(x, 32));
  h->acc = _mm256_add_epi64(h->acc, _mm256_add_epi64(d, prod));
  h->key = _mm256_add_epi64(h->key, _mm256_set1_epi64x((long long)HS_INC));
}
 
static inline void hs_store(const hstate *h, uint64_t a[4])
{
  _mm256_storeu_si256((__m256i *)a, h->acc);
}
 
#elif defined(HASH_SIMD_SSE2)
 
typedef struct { __m128i acc0, acc1, key0, key1; } hstate;
 
static inline void hs_init(hstate *h, uint64_t s)
{
  uint64_t k[4] = HS_INIT_KEYS;
  const __m128i sv = _mm_set1_epi64x((long long)s);
  h->acc0 = _mm_xor_si128(sv, _mm_set_epi64x((long long)0xA0761D6478BD642FULL, 0));
  h->acc1 = _mm_xor_si128(sv, _mm_set_epi64x((long long)0x8EBC6AF09C88C6E3ULL,
                                             (long long)0xE7037ED1A0B428DBULL));
  h->key0 = _mm_loadu_si128((const __m128i *)k);
  h->key1 = _mm_loadu_si128((const __m128i *)(k + 2));
}
 
static inline void hs_block(hstate *h, const uint8_t *p)
{
  __m128i inc = _mm_set1_epi64x((long long)HS_INC);
  __m128i d0 = _mm_loadu_si128((const __m128i *)p);
  __m128i d1 = _mm_loadu_si128((const __m128i *)(p + 16));
  __m128i x0 = _mm_xor_si128(d0, h->key0);
  __m128i x1 = _mm_xor_si128(d1, h->key1);
  __m128i p0 = _mm_mul_epu32(x0, _mm_srli_epi64(x0, 32));
  __m128i p1 = _mm_mul_epu32(x1, _mm_srli_epi64(x1, 32));
  h->acc0 = _mm_add_epi64(h->acc0, _mm_add_epi64(d0, p0));
  h->acc1 = _mm_add_epi64(h->acc1, _mm_add_epi64(d1, p1));
  h->key0 = _mm_add_epi64(h->key0, inc);
  h->key1 = _mm_add_epi64(h->key1, inc);
}
 
static inline void hs_store(const hstate *h, uint64_t a[4])
{
  _mm_storeu_si128((__m128i *)a,       h->acc0);
  _mm_storeu_si128((__m128i *)(a + 2), h->acc1);
}
 
#elif defined(HASH_SIMD_NEON)
 
typedef struct { uint64x2_t acc0, acc1, key0, key1; } hstate;

static inline void hs_init(hstate *h, uint64_t s)
{
  static const uint64_t ca[4] = { 0, 0xA0761D6478BD642FULL,
                                     0xE7037ED1A0B428DBULL,
                                     0x8EBC6AF09C88C6E3ULL };
  uint64_t k[4] = HS_INIT_KEYS;
  const uint64x2_t sv = vdupq_n_u64(s);
  h->acc0 = veorq_u64(sv, vld1q_u64(ca));
  h->acc1 = veorq_u64(sv, vld1q_u64(ca + 2));
  h->key0 = vld1q_u64(k);
  h->key1 = vld1q_u64(k + 2);
}

static inline void hs_block(hstate *h, const uint8_t *p)
{
  uint64x2_t inc = vdupq_n_u64(HS_INC);
  uint64x2_t d0 = vreinterpretq_u64_u8(vld1q_u8(p));
  uint64x2_t d1 = vreinterpretq_u64_u8(vld1q_u8(p + 16));
  uint64x2_t x0 = veorq_u64(d0, h->key0);
  uint64x2_t x1 = veorq_u64(d1, h->key1);
  uint64x2_t p0 = vmull_u32(vmovn_u64(x0), vshrn_n_u64(x0, 32));
  uint64x2_t p1 = vmull_u32(vmovn_u64(x1), vshrn_n_u64(x1, 32));
  h->acc0 = vaddq_u64(h->acc0, vaddq_u64(d0, p0));
  h->acc1 = vaddq_u64(h->acc1, vaddq_u64(d1, p1));
  h->key0 = vaddq_u64(h->key0, inc);
  h->key1 = vaddq_u64(h->key1, inc);
}
 
static inline void hs_store(const hstate *h, uint64_t a[4])
{
  vst1q_u64(a,     h->acc0);
  vst1q_u64(a + 2, h->acc1);
}
 
#else  // scalar fallback, same arithmetic
 
typedef struct { uint64_t acc[4], key[4]; } hstate;
 
static inline void hs_init(hstate *h, uint64_t s)
{
  const uint64_t a[4] = { s, s ^ 0xA0761D6478BD642FULL,
                             s ^ 0xE7037ED1A0B428DBULL,
                             s ^ 0x8EBC6AF09C88C6E3ULL };
  const uint64_t k[4] = HS_INIT_KEYS;
  memcpy(h->acc, a, sizeof a);
  memcpy(h->key, k, sizeof k);
}
 
static inline void hs_block(hstate *h, const uint8_t *p)
{
  for (int i = 0; i < 4; i++)
  {
    uint64_t d, x;
    memcpy(&d, p + 8 * i, 8);
    x = d ^ h->key[i];
    h->acc[i] += d + (uint64_t)(uint32_t)x * (uint64_t)(uint32_t)(x >> 32);
    h->key[i] += HS_INC;
  }
}
 
static inline void hs_store(const hstate *h, uint64_t a[4])
{
  memcpy(a, h->acc, 4 * sizeof(uint64_t));
}
 
#endif


static inline uint32_t hs_final(const hstate *h_state, uint64_t HASH_SLOTS)
{
  uint64_t a[4];
  hs_store(h_state, a);
  uint64_t r = (ROTL64(a[0], 5) ^ a[1]) * HASH_K;
  r = (ROTL64(r, 5) ^ a[2]) * HASH_K;
  r = (ROTL64(r, 5) ^ a[3]) * HASH_K;
  return (uint32_t)(((r >> 32) * HASH_SLOTS) >> 32);
}

static uint32_t hash_sampled(const uint8_t *p, uint32_t len, uint64_t HASH_SLOTS)
{
  hstate h;
  hs_init(&h, (uint64_t)len * HASH_K);
  const uint8_t *mid  = p + HASH_EDGE;
  const uint8_t *tail = p + len - HASH_EDGE;
  const uint32_t step = (len - 2 * HASH_EDGE) / HASH_SAMPLES;
  uint32_t i = 0, j = 0, k = 0;

  for (; i < HASH_EDGE; i += 32)
    hs_block(&h, p + i);
  for (; j < HASH_SAMPLES; j++)
    hs_block(&h, mid + (size_t)j * step);
  for (; k < HASH_EDGE; k += 32)
    hs_block(&h, tail + k);

  return hs_final(&h, HASH_SLOTS);
}

static inline uint32_t hash_string(const uint8_t *p, uint32_t len, uint64_t HASH_SLOTS)
{
  if (len > HASH_SAMPLE_MIN) {
    return hash_sampled(p, len, HASH_SLOTS);
  }
  uint64_t h = (uint64_t)len * HASH_K, t, w;
  uint32_t lo, hi;
  if (len >= 32) {
    const uint8_t *end = p + len;
    hstate h_state;
    hs_init(&h_state, h);
    while (len > 32)
    {
      hs_block(&h_state, p);
      p += 32;
      len -= 32;
    }
    hs_block(&h_state, end - 32);

    uint64_t a[4];
    hs_store(&h_state, a);
    uint64_t r = (ROTL64(a[0], 5) ^ a[1]) * HASH_K;
    r = (ROTL64(r, 5) ^ a[2]) * HASH_K;
    r = (ROTL64(r, 5) ^ a[3]) * HASH_K;
    return (uint32_t)(((r >> 32) * HASH_SLOTS) >> 32);
  }
  if (len >= 8)
  {
    const uint8_t *end = p + len;
    while (len > 8)
    {
      memcpy(&w, p, 8);
      h = (((h << 5) | (h >> 59)) ^ w) * HASH_K;
      p += 8;
      len -= 8;
    }
    memcpy(&t, end - 8, 8);
  }
  else if (len >= 4)
  {
    memcpy(&lo, p, 4);
    memcpy(&hi, p + len - 4, 4);
    t = lo | ((uint64_t)hi << 32);
  }
  else if (len)
  {
    t = p[0] | ((uint64_t)p[len >> 1] << 8) | ((uint64_t)p[len - 1] << 16);
  }
  else
  {
    t = 0;
  }
  h = (((h << 5) | (h >> 59)) ^ t) * HASH_K;
  return (uint32_t)(((h >> 32) * HASH_SLOTS) >> 32);
}

static uint32_t hash_lookup(unsigned char **hash_table, unsigned char *query_start, 
                            uint32_t query_length, void **payload_retrieved, uint64_t HASH_SLOTS)
{
  unsigned char *array;
  uint32_t key_len = 0;
  if ((array = *(hash_table + hash_string(query_start, query_length, HASH_SLOTS))) == NULL)
  {
    *payload_retrieved = NULL;
    return false;
  }
  key_len = *array;
loop:
  if (key_len >= 128) { key_len = ((key_len & 0x7f) << 8) | array[1]; ++array; }
  ++array;
  if (key_len == query_length && mem_eq(query_start, array, key_len))
  {
    memcpy(payload_retrieved, array + key_len, PAYLOAD_SIZE_BYTES);
    return true;
  }
  array += key_len + PAYLOAD_SIZE_BYTES;
  key_len = *array;
  if (key_len == 0) { *payload_retrieved = 0; return false; }
  goto loop;
}

static uint32_t hash_delete(unsigned char **hash_table, unsigned char *query_start, uint32_t query_length, uint64_t HASH_SLOTS)
{
    uint32_t idx = hash_string(query_start, query_length, HASH_SLOTS);
    unsigned char *array = hash_table[idx];
    if (!array) return false;

    unsigned char *array_start = array;
    uint32_t key_len = *array;
    unsigned char *target_length_encode_start = NULL;
    uint32_t target_key_len = 0;
    unsigned char *length_encode_word_start;
loop:
    length_encode_word_start = array;
    if (key_len >= 128) { key_len = ((key_len & 0x7f) << 8) | array[1]; ++array; }
    ++array;
    if (key_len == query_length && mem_eq(query_start, array, key_len)) {
        target_length_encode_start = length_encode_word_start;
        target_key_len = key_len;
        query_length = SKIP_QUERY;
    }
    array += key_len + PAYLOAD_SIZE_BYTES;
    key_len = *array;
    if (key_len == 0) goto delete_key;
    goto loop;
delete_key:
    if (query_length != SKIP_QUERY) return false;
    uint32_t target_key_full_size = (target_key_len >= 128 ? 2 : 1) + target_key_len + PAYLOAD_SIZE_BYTES;
    uint32_t bytes_before_target = target_length_encode_start - array_start;
    uint32_t existing_array_size = array - array_start + 1;
    uint32_t bytes_after_target = existing_array_size - bytes_before_target - target_key_full_size;
    uint32_t new_array_size = bytes_before_target + bytes_after_target;

    if (new_array_size > 1) {
      memmove(array_start + bytes_before_target,
             array_start + bytes_before_target + target_key_full_size,
             bytes_after_target);
      hash_table[idx] = realloc(array_start, new_array_size);
      if (__builtin_expect(hash_table[idx] == NULL, 0)) abort();
    } else {
      free(*(hash_table + idx));
      *(hash_table + idx) = NULL;
    }
    return true;
}

static uint32_t new_trie(HAT_trie *ds)
{
  if (ds->NUM_TRIES >= ds->TRIE_PACK_CAPACITY)
  {
    ds->TRIE_PACK_CAPACITY += TRIE_PACK_CAPACITY_GROWTH;
    ds->trie_pack = (unsigned char *)realloc(ds->trie_pack, (ds->TRIE_PACK_CAPACITY * TRIE_SIZE));
    if (__builtin_expect(ds->trie_pack == NULL, 0)) abort();
    memset(ds->trie_pack + (ds->NUM_TRIES * TRIE_SIZE), 0, TRIE_PACK_CAPACITY_GROWTH * TRIE_SIZE);
  }
  return (ds->NUM_TRIES++ * TRIE_SIZE);
}

uint32_t HAT_trie_init(HAT_trie *ds, uint32_t hash_slots, uint32_t bucket_size_lim)
{
  if (bucket_size_lim < MIN_BUCKET_LIM || bucket_size_lim > MAX_BUCKET_LIM) { 
    puts("Keep the max bucket size between 16 and 131000 strings"); return false; 
  }
  if (hash_slots < MIN_HASH_SLOTS || hash_slots > MAX_HASH_SLOTS) {
    puts("Keep the hash slots below 262145 and at least 2. Try increasing bucket size instead."); return false;
  }
  ds->HASH_SLOTS = hash_slots;
  ds->BUCKET_SIZE_LIM = bucket_size_lim;
  ds->TRIE_PACK_CAPACITY = INIT_TRIE_PACK_CAPACITY;
  ds->NUM_TRIES = 0;
  ds->trie_pack = (unsigned char *)calloc(ds->TRIE_PACK_CAPACITY, TRIE_SIZE);
  if (__builtin_expect(ds->trie_pack == NULL, 0)) abort();
  new_trie(ds);
  release_free_memory();
  return true;
}

uint32_t HAT_trie_search(HAT_trie *ds, unsigned char *word, uint32_t word_length, void **payload_retrieved)
{
  unsigned char **c_trie = (unsigned char **)ds->trie_pack;
  unsigned char *x;
  register uint32_t i = 0;

  while (i < word_length)
  {
    if ((x = *(c_trie + *(word + i))) == NULL) return false;
    ++i;

    if (is_it_a_trie(x))
    {    
      c_trie = (unsigned char **)(ds->trie_pack + get_trie_offset_from_pointer(x));
    }
    else
    {
      if (i == word_length)
      {
        if (*(uint32_t *)x == 1)
        {
          *payload_retrieved = *(((void **)x) + 1);
          return true;
        }
        else
        {
          *payload_retrieved = NULL;
          return false;
        }
      }
      return hash_lookup(((unsigned char **)x) + 2, word + i, word_length - i, payload_retrieved, ds->HASH_SLOTS);
    }
  }
  if (*(uintptr_t *)c_trie == 1)
  {
    *payload_retrieved = *(void **)(c_trie + TRIE_PAYLOAD_OFFSET);
    return true;
  }
  else
  {    
    *payload_retrieved = NULL;
    return false;
  }
}

uint32_t HAT_trie_remove(HAT_trie *ds, unsigned char *word, uint32_t word_length)
{
  unsigned char **c_trie = (unsigned char **)ds->trie_pack;
  unsigned char *x;
  register uint32_t i = 0;
  
  while (i < word_length)
  {
    if ((x = *(c_trie + *(word + i))) == NULL) return false;
    ++i;

    if (is_it_a_trie(x))
    {
      c_trie = (unsigned char **)(ds->trie_pack + get_trie_offset_from_pointer(x));
    }
    else
    {
      if (i == word_length)
      {
        if (*(uint32_t *)x == 1)
        {
          *(uint32_t *)x = 0;
          *(((void **)x) + 1) = NULL;
          if (*(uint32_t *)(((uint32_t *)x) + 1) == 0)  {
            free(x);
            *(c_trie + *(word + (i - 1))) = NULL;
          }
          return true;
        }
        return false;
      }

      if (hash_delete(((unsigned char **)x) + 2, word + i, word_length - i, ds->HASH_SLOTS))  {
        *(uint32_t *)(((uint32_t *)x) + 1) -= 1;
        if (*(uint32_t *)(((uint32_t *)x) + 1) == 0) {
          if (*(uint32_t *)x == 0) {
            free(x);
            *(c_trie + *(word + (i - 1))) = NULL;
          }
        }
        return true;
      } 
      return false;
    }
  }
  if (*(uintptr_t *)c_trie == 1)
  {
    *(uintptr_t *)c_trie = 0;
    *(void **)(c_trie + TRIE_PAYLOAD_OFFSET) = NULL;
    return true;
  }
  return false;
}

static uint32_t hash_insert_direct(unsigned char **hash_table, unsigned char *query_start,
                                   uint32_t query_length, void *payload, uint64_t HASH_SLOTS)
{
  unsigned char *array, *array_start, *tmp;
  uint32_t array_offset, idx, key_len, is_long_str;
  idx = hash_string(query_start, query_length, HASH_SLOTS);

  if ((array = *(hash_table + idx)) == NULL)
  {
    array_start = array;
    goto insert;
  } 
  array_start = array;
  while (*array != '\0')
  {
    if ((key_len = *array) >= 128)
    {
      key_len = ((key_len & 0x7f) << 8) | *(array + 1);
      ++array;
    }
    array += 1 + key_len + PAYLOAD_SIZE_BYTES;
  }
insert:
  array_offset = array - array_start;
  is_long_str  = query_length >= 128;
  tmp = malloc(array_offset + is_long_str + query_length + PAYLOAD_SIZE_BYTES + 2);
  if (__builtin_expect(tmp == NULL, 0)) abort();
  if (array_offset != 0)
  {
    memcpy(tmp, *(hash_table + idx), array_offset); 
    free(*(hash_table + idx));
  }
  *(hash_table + idx) = array = tmp;
  array += array_offset;
  if (is_long_str) 
  {
    *array = (unsigned char)(0x80 | ((query_length >> 8) & 0x7F));
    ++array;
    *array = (unsigned char)(query_length & 0xFF);
  } 
  else 
  {
    *array = (unsigned char)query_length;
  }
  memcpy(array + 1, query_start, query_length);
  memcpy(array + 1 + query_length, &payload, PAYLOAD_SIZE_BYTES);
  *(array + 1 + query_length + PAYLOAD_SIZE_BYTES) = '\0';
  return true;
}

static void split_pure(unsigned char *bucket, unsigned char **c_trie, uint64_t HASH_SLOTS)
{
  unsigned char *array, *slot;
  unsigned char *x;

  for (uint32_t key_len = 0, i = 0; i < HASH_SLOTS; ++i)
  {
    array = *((((unsigned char **)bucket) + 2) + i);
    if (array == NULL) continue;
    slot = array;
    while (*array != '\0')
    {
      if ((key_len = *array) >= 128)
      {
        key_len = ((key_len & 0x7f) << 8) | *(array + 1);
        ++array;
      }
      ++array; 
      x = *(c_trie + *array);
      if (x == NULL)
      {
        x = (unsigned char *)calloc(HASH_SLOTS + 2, sizeof(void *));
        if (__builtin_expect(x == NULL, 0)) abort();
        *(c_trie + *array) = x;
      }
      if ((key_len - 1) == 0)
      {
        *(uint32_t *)x = 1;
        *(((void **)x) + 1) = *(void **)(array + key_len);
      }
      else
      {
        hash_insert_direct(((unsigned char **)x) + 2, array + 1, key_len - 1, *(void **)(array + key_len), HASH_SLOTS);
        *(uint32_t *)(((uint32_t *)x) + 1) += 1;
      }
      array += key_len + PAYLOAD_SIZE_BYTES;
    }
    free(slot);
  }
  free(bucket);
}

static uint32_t hash_insert(unsigned char **hash_table, unsigned char *query_start, uint32_t query_length, void *payload, uint64_t HASH_SLOTS)
{
  unsigned char *array, *array_start, *tmp;
  uint32_t array_offset, key_len, idx, is_long_str;
  idx = hash_string(query_start, query_length, HASH_SLOTS);
  if ((array = *(hash_table + idx)) == NULL)
  {
    array_start = array;
    goto insert;
  }
  array_start = array;
  key_len = *array;
loop:
  if (key_len >= 128) { key_len = ((key_len & 0x7f) << 8) | array[1]; ++array; }
  ++array;
  if (key_len == query_length && mem_eq(query_start, array, key_len)) return false;
  array += key_len + PAYLOAD_SIZE_BYTES;
  key_len = *array;
  if (key_len == 0)  goto insert;
  goto loop;
insert:
  is_long_str = query_length >= 128;
  array_offset = array - array_start;

  tmp = malloc(is_long_str + query_length + array_offset + PAYLOAD_SIZE_BYTES + 2);
  if (__builtin_expect(tmp == NULL, 0)) abort();
  if (array_offset != 0)
  {
    memcpy(tmp, *(hash_table + idx), array_offset); 
    free(*(hash_table + idx));
  }
  *(hash_table + idx) = array = tmp;
  array_start = array;
  array += array_offset;
  if (is_long_str) 
  {
    *array = (unsigned char)(0x80 | ((query_length >> 8) & 0x7F));
    ++array;
    *array = (unsigned char)(query_length & 0xFF);
  } 
  else 
  {
    *array = (unsigned char)query_length;
  }
  memcpy(array + 1, query_start, query_length);
  memcpy(array + 1 + query_length, &payload, PAYLOAD_SIZE_BYTES);
  *(array + 1 + query_length + PAYLOAD_SIZE_BYTES) = '\0';
  return true;
}

static uint32_t hash_update(unsigned char **hash_table, unsigned char *query_start, uint32_t query_length, void *payload, uint64_t HASH_SLOTS)
{
  unsigned char *array;
  uint32_t key_len = 0;
  if ((array = *(hash_table + hash_string(query_start, query_length, HASH_SLOTS))) == NULL) 
    return false;
  
  key_len = *array;
loop:
  if (key_len >= 128) { key_len = ((key_len & 0x7f) << 8) | array[1]; ++array; }
  ++array;
  if (key_len == query_length && mem_eq(query_start, array, key_len))
  {
    memcpy(array + key_len, &payload, PAYLOAD_SIZE_BYTES);
    return true;
  }
  array += key_len + PAYLOAD_SIZE_BYTES;
  key_len = *array;
  if (key_len == 0) { return false; }
  goto loop;
}

uint32_t HAT_trie_insert(HAT_trie *ds, unsigned char *word, uint32_t word_length, void *payload)
{
  unsigned char **c_trie = (unsigned char **)ds->trie_pack;
  unsigned char *x;
  uint32_t current_trie_offset = 0;
  register uint32_t i = 0;
  
  while (i < word_length)
  {
    if ((x = *(c_trie + *(word + i))) == NULL) {
      unsigned char *node = (unsigned char *)calloc(ds->HASH_SLOTS + 2, sizeof(void *));
      if (__builtin_expect(node == NULL, 0)) abort();
      *(c_trie + *(word + i)) = node;
      if (i + 1 == word_length)
      {
        *(uint32_t *)node = 1;
        *(((void **)node) + 1) = payload;
      }
      else
      {
        hash_insert(((unsigned char **)node) + 2, word + (i + 1), word_length - (i + 1), payload, ds->HASH_SLOTS);
        *(uint32_t *)(((uint32_t *)node) + 1) = 1;
      }
      return true;
    }

    ++i;
    if (is_it_a_trie(x))
    {
      current_trie_offset = get_trie_offset_from_pointer(x);
      c_trie = (unsigned char **)(ds->trie_pack + current_trie_offset);
    }
    else
    {
      if (i == word_length)
      {
        if (*(uint32_t *)x == 1)
        {
          return false;
        }
        else
        {     
          *(uint32_t *)x = 1;
          *(((void **)x) + 1) = payload;
          return true;
        }
      }
      
      if (hash_insert(((unsigned char **)x) + 2, word + i, word_length - i, payload, ds->HASH_SLOTS))
      {
        *(uint32_t *)(((uint32_t *)x) + 1) += 1;
        if (*(uint32_t *)(((uint32_t *)x) + 1) > ds->BUCKET_SIZE_LIM) {
          uint64_t trie_offset = new_trie(ds);
          c_trie = (unsigned char **)(ds->trie_pack + current_trie_offset);
          *(c_trie + *(word + (i - 1))) = set_trie_offset_as_pointer(trie_offset);
          c_trie = (unsigned char **)(ds->trie_pack + trie_offset);
          *(uintptr_t *)c_trie = *(uint32_t *)x;
          *(void **)(c_trie + TRIE_PAYLOAD_OFFSET) = *(((void **)x) + 1); 
          split_pure(x, c_trie, ds->HASH_SLOTS);
        }
        return true;
      }
      return false;
    }
  }
  if (*(uintptr_t *)c_trie == 1)
  {
    return false;
  }
  else
  {
    *(uintptr_t *)c_trie = 1;
    *(void **)(c_trie + TRIE_PAYLOAD_OFFSET) = payload;
    return true;
  }
}

uint32_t HAT_trie_update(HAT_trie *ds, unsigned char *word, uint32_t word_length, void *payload)
{
  unsigned char **c_trie = (unsigned char **)ds->trie_pack;
  unsigned char *x;
  uint32_t current_trie_offset = 0;
  register uint32_t i = 0;

  while (i < word_length)
  {
    if ((x = *(c_trie + *(word + i))) == NULL) return false;
    ++i;

    if (is_it_a_trie(x))
    {
      current_trie_offset = get_trie_offset_from_pointer(x);
      c_trie = (unsigned char **)(ds->trie_pack + current_trie_offset);
    }
    else
    {
      if (i == word_length)
      {
        if (*(uint32_t *)x == 1)
        {
          *(((void **)x) + 1) = payload;
          return true;
        }
        return false;
      }
      if (hash_update(((unsigned char **)x) + 2, word + i, word_length - i, payload, ds->HASH_SLOTS))  return true;

      return false;
    }
  }

  if (*(uintptr_t *)c_trie == 1)
  {    
    *(void **)(c_trie + TRIE_PAYLOAD_OFFSET) = payload;
    return true;
  }
  return false;

}

static uint32_t traverse_trie_in_sort_order(HAT_trie *ds, unsigned char **c_trie, uint64_t local_depth)
{
  unsigned char *x, *slot;
  uint32_t i, j, max_trie_depth = 0;

  if (local_depth > max_trie_depth) max_trie_depth = local_depth;
  for (i = MIN_RANGE; i < MAX_RANGE; ++i)
  {
    if ((x = *(c_trie + i)) == NULL) continue;
    if (is_it_a_trie(x))
    {
      unsigned char **parent_trie = c_trie;
      c_trie = (unsigned char **)(ds->trie_pack + get_trie_offset_from_pointer(x));
      traverse_trie_in_sort_order(ds, c_trie, local_depth + 1);
      c_trie = parent_trie;
    }
    else
    {
      uint64_t hash_slots = ds->HASH_SLOTS;
      for (j = 0; j < hash_slots; j++)
      {
        slot = *((((unsigned char **)x) + 2) + j);
        if (slot != NULL) free(slot);  
      }
      free(x);
    }
  }
  return max_trie_depth;
}

uint64_t HAT_trie_destroy(HAT_trie *ds)
{
  uint32_t max_trie_depth = traverse_trie_in_sort_order(ds, (unsigned char **)ds->trie_pack, 1);
  free(ds->trie_pack);
  ds->trie_pack = NULL;
  release_free_memory();
  return max_trie_depth;
}

stat_report HAT_trie_get_stats(HAT_trie *ds) {
    stat_report report;
    report.trie_size = TRIE_SIZE;
    report.trie_pack_capacity = ds->TRIE_PACK_CAPACITY;
    report.hash_slots = ds->HASH_SLOTS;
    report.bucket_size_lim = ds->BUCKET_SIZE_LIM;
    report.num_tries = ds->NUM_TRIES;
#if defined(__AVX2__)
    report.SIMD_details = "AVX2 (32-byte; 16-byte ops for short strings)";
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
    report.SIMD_details = "SSE2 (16-byte)";
#elif (defined(__aarch64__) && defined(__ARM_NEON)) || defined(_M_ARM64)
    report.SIMD_details = "NEON (16-byte)";
#else
    report.SIMD_details = "none (scalar, 64-bit words)";
#endif
#if defined(__GLIBC__)
    report.allocator = "system (glibc malloc)";
#elif defined(__APPLE__)
    report.allocator = "system (macOS malloc)";
#else
    report.allocator = "system (libc malloc)";
#endif
    return report;
}

const char * HAT_trie_version(HAT_trie *ds, char* message)  {
  stat_report report = HAT_trie_get_stats(ds);
  char *extra_details = "SIMD-hash: enabled -> with sampling for long strings | (NG version)";
  memset(message, 0, VERSION_MSG_BUFFER_SIZE);    
  snprintf(message, VERSION_MSG_BUFFER_SIZE, "| %s | %s | %llu %llu | (%u/%u/%u)", report.SIMD_details, extra_details, (unsigned long long)report.hash_slots, 
                                                                                       (unsigned long long)report.bucket_size_lim, HASH_SAMPLE_MIN, HASH_EDGE, HASH_SAMPLES);
  return message;
}
