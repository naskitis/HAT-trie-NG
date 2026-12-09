/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_ng_main.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * E-mail:  askitisn@gmail.com
 * GitHub:  https://github.com/naskitis/HAT-trie-NG
 * Website: www.naskitis.com
 *
 * This file is part of HAT-trie NG.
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

#if !defined(_POSIX_C_SOURCE) || _POSIX_C_SOURCE < 200112L
#define _POSIX_C_SOURCE 200112L
#endif

#include <fcntl.h>

static inline void advise_sequential(int fd) {
#if defined(__APPLE__)
    fcntl(fd, F_RDAHEAD, 1);
#elif defined(__linux__)
    posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
#else
    (void)fd;
#endif
}

#if !defined(__linux__)
static inline void *memrchr(const void *s, int c, size_t n) {
    const unsigned char *p = (const unsigned char *)s + n;
    while (n--) {
        if (*--p == (unsigned char)c) {
            return (void *)p;
        }
    }
    return NULL;
}
#endif

/*
 * Streaming input.
 *
 * The dataset is read in fixed-size chunks. Each chunk holds only *complete* lines: a partial line at the
 * end of a chunk is carried over to the front of the next one. Newlines are converted to '\0' (untimed),
 * then the timer wraps the loop over every string in the chunk, exactly like the old in-memory loop.
 * The clock is therefore read twice per chunk instead of twice per string, and the elapsed time is
 * accumulated in integer nanoseconds so no precision is lost across chunks.
 *
 * STREAM_CHUNK_BYTES must be comfortably larger than the longest line (~32 KB).
 */
#ifndef STREAM_CHUNK_BYTES
#define STREAM_CHUNK_BYTES (1u << 20)   /* 1 MiB */
#endif
#if STREAM_CHUNK_BYTES < (64u * 1024u)
#error "STREAM_CHUNK_BYTES must be at least 64 KiB"
#endif

HAT_trie ds;
static uint64_t total_searched = 0;
static uint64_t total_inserted = 0;
static uint64_t _inserted = 0;
static uint64_t _found = 0;

static double print_mem(void)
{
  char buf[1024], line[256], name[32];
  unsigned long vsize, kb;
  long rss;
  double page = (double)sysconf(_SC_PAGESIZE), vsz;
  FILE *f = fopen("/proc/self/stat", "r");

  if (!f) return -1.0;
  if (!fgets(buf, sizeof buf, f)) { fclose(f); return -1.0; }
  fclose(f);

  char *p = strrchr(buf, ')');
  if (!p || sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %*u %*u %*d %*d %*d %*d %*d %*d %*u %lu %ld", &vsize, &rss) != 2)
    return -1.0;

  vsz = vsize / TO_MiB;
  printf("%-16s %10.3f MiB\n", "VSZ", vsz);
  printf("%-16s %10.3f MiB\n", "RSS(stat)", rss * page / TO_MiB);

  f = fopen("/proc/self/status", "r");
  if (f)
  {
    while (fgets(line, sizeof line, f))
      if (sscanf(line, "%31[^:]: %lu kB", name, &kb) == 2 &&
          (!strcmp(name, "VmPeak") || !strcmp(name, "VmSize") ||
           !strcmp(name, "VmSwap") || !strcmp(name, "VmHWM")))
        printf("%-17s %9.3f MiB\n", name, kb / 1024.0);
    fclose(f);
  }

  f = fopen("/proc/self/smaps_rollup", "r");
  if (f)
  {
    while (fgets(line, sizeof line, f))
      if (sscanf(line, "%31[^:]: %lu kB", name, &kb) == 2 &&
          (!strcmp(name, "Rss") || !strcmp(name, "Pss") || !strcmp(name, "Pss_Anon") || !strcmp(name, "Pss_File") ||
           !strcmp(name, "Pss_Shmem") || !strcmp(name, "Private_Clean") || !strcmp(name, "Private_Dirty") || !strcmp(name, "Shared_Clean") ||
           !strcmp(name, "Shared_Dirty") || !strcmp(name, "Swap") || !strcmp(name, "SwapPss") || !strcmp(name, "AnonHugePages")))
        printf("%-16s %10.3f MiB\n", name, kb / 1024.0);
    fclose(f);
  }
  return vsz;
}

void set_terminator(unsigned char *buffer, uint64_t length)
{
  for (register uint64_t i = 0; i < length; ++i)
    if (*(buffer + i) == '\n') *(buffer + i) = '\0';
}

typedef struct {
  int fd;
  int eof;
  unsigned char *buf;     /* STREAM_CHUNK_BYTES + 1 bytes */
  size_t carry_off;       /* partial line left over from the previous chunk ... */
  size_t carry_len;       /* ... moved to the front of buf on the next call */
} line_stream;

static void stream_open(line_stream *s, const char *path)
{
  s->fd = open(path, O_RDONLY);
  if (s->fd < 0) { puts(BAD_INPUT); exit(1); }
  advise_sequential(s->fd);

  s->buf = (unsigned char *)malloc((size_t)STREAM_CHUNK_BYTES + 1);
  if (!s->buf) { fprintf(stderr, "cannot allocate %u bytes for the read buffer\n", (unsigned)STREAM_CHUNK_BYTES + 1); exit(1); }
  s->eof = 0;
  s->carry_off = 0;
  s->carry_len = 0;
}

static void stream_close(line_stream *s)
{
  close(s->fd);
  free(s->buf);
  s->buf = NULL;
}

/*
 * Refill the buffer and return the number of bytes at s->buf that hold complete, '\0'-terminated strings.
 * Returns 0 at end of input. Every string, including empty ones, is terminated by a '\0'.
 */
static size_t stream_next(line_stream *s)
{
  size_t have = s->carry_len;
  size_t ready;

  if (have) memmove(s->buf, s->buf + s->carry_off, have);

  while (!s->eof && have < STREAM_CHUNK_BYTES)
  {
    ssize_t n = read(s->fd, s->buf + have, STREAM_CHUNK_BYTES - have);
    if (n < 0) { if (errno == EINTR) continue; perror("read"); exit(1); }
    if (n == 0) { s->eof = 1; break; }
    have += (size_t)n;
  }

  if (s->eof)
  {
    if (have == 0) return 0;
    if (s->buf[have - 1] != '\n') s->buf[have++] = '\n';   /* last line had no newline; the +1 byte makes room */
    ready = have;
    s->carry_len = 0;
  }
  else
  {
    unsigned char *last_nl = (unsigned char *)memrchr(s->buf, '\n', have);
    if (!last_nl) { fprintf(stderr, "line longer than %u bytes: increase STREAM_CHUNK_BYTES\n", (unsigned)STREAM_CHUNK_BYTES); exit(1); }
    ready = (size_t)(last_nl - s->buf) + 1;
    s->carry_off = ready;
    s->carry_len = have - ready;
  }

  set_terminator(s->buf, ready);
  return ready;
}

static inline uint64_t elapsed_ns(const struct timespec *start, const struct timespec *stop)
{
  return (uint64_t)((int64_t)(stop->tv_sec - start->tv_sec) * 1000000000LL + (int64_t)(stop->tv_nsec - start->tv_nsec));
}

double perform_insert(char *to_insert)
{
  line_stream s;
  struct timespec start, stop;
  uint64_t insert_ns = 0;
  char *payload = NULL;
  size_t ready;

  stream_open(&s, to_insert);

  while ((ready = stream_next(&s)) != 0)
  {
    unsigned char *buffer = s.buf;
    const unsigned char *end = s.buf + ready;
    register uint32_t word_length = 0;

    clock_gettime(CLOCK_MONOTONIC, &start);
    do {
      word_length = strlen((const char *)buffer);
      if (HAT_trie_insert(&ds, buffer, word_length, payload)) ++_inserted;
      ++total_inserted;
      buffer += word_length + 1;
    } while (buffer < end);
    clock_gettime(CLOCK_MONOTONIC, &stop);

    insert_ns += elapsed_ns(&start, &stop);
  }

  stream_close(&s);
  release_free_memory();
  return (double)insert_ns * 1e-9;
}

double perform_search(char *to_insert)
{
  line_stream s;
  struct timespec start, stop;
  uint64_t search_ns = 0;
  void *payload = NULL;
  size_t ready;

  stream_open(&s, to_insert);

  while ((ready = stream_next(&s)) != 0)
  {
    unsigned char *buffer = s.buf;
    const unsigned char *end = s.buf + ready;
    register uint32_t word_length = 0;

    clock_gettime(CLOCK_MONOTONIC, &start);
    do {
      word_length = strlen((const char *)buffer);
      if (HAT_trie_search(&ds, buffer, word_length, &payload)) {
      //if (HAT_trie_update(&ds, buffer, word_length, payload)) {
      //if (HAT_trie_remove(&ds, buffer, word_length)) {
        ++_found;
      }
      ++total_searched;
      buffer += word_length + 1;
    } while (buffer < end);
    clock_gettime(CLOCK_MONOTONIC, &stop);

    search_ns += elapsed_ns(&start, &stop);
  }

  stream_close(&s);
  release_free_memory();
  return (double)search_ns * 1e-9;
}

int main(int argc, char **argv)
{
  (void)argc;
  double vsize, insert_real_time = 0.0, search_real_time = 0.0;

  if (argv[1] == NULL || argv[2] == NULL || argv[3] == NULL || argv[4] == NULL)
  {
    puts("Incorrect usage. Example: ./nikolas_askitis_hat_trie [hash slots] [bucket limit] [file-insert] [file-search]");
    exit(1);
  }

  uint32_t HASH_SLOTS = atoi(argv[1]);
  uint32_t BUCKET_SIZE_LIM = atoi(argv[2]);

  if (!HAT_trie_init(&ds, HASH_SLOTS, BUCKET_SIZE_LIM)) {
    fputs("HAT_trie_init failed: check hash slots / bucket limit\n", stderr);
    return false;
  }

  insert_real_time = perform_insert(argv[3]);
  search_real_time = perform_search(argv[4]);

  vsize = print_mem();
  stat_report hat_stats = HAT_trie_get_stats(&ds);
  hat_stats.max_trie_depth = HAT_trie_destroy(&ds);

  char message[VERSION_MSG_BUFFER_SIZE];
  printf("\nHAT-trie-NG: %.3f %.3f %.3f %llu %llu %s\n", vsize, insert_real_time, search_real_time, (unsigned long long)_inserted, (unsigned long long)_found, HAT_trie_version(&ds, message));
  printf("          output format: <vsize (MiB)> <insert (sec)> <search time (sec)> <num_inserted> <num_found> | <SIMD> | <hash type> | <version> | <slots> <limit> | <hash heuristics>\n");
  printf("          HAT-trie variant = Hybrid HAT-trie -> no | HAT+trie -> no | Pure HAT-trie -> yes\n");
  printf("          Supports UTF-8 and 64-bit pointer payload - only pointer is stored and retrieved\n");
  printf("          Memory allocator: %s\n", hat_stats.allocator);
  printf("          SIMD enabled: %s\n", hat_stats.SIMD_details);
  printf("          num slots = %llu\n", (unsigned long long)hat_stats.hash_slots);
  printf("          burst limit = %llu\n", (unsigned long long)hat_stats.bucket_size_lim);
  printf("          num tries = %llu\n", (unsigned long long)hat_stats.num_tries);
  printf("          max trie depth = %llu\n", (unsigned long long)hat_stats.max_trie_depth);
  printf("          total tries allocated = %u\n", hat_stats.trie_pack_capacity);
  printf("          trie pack size = %.3f MiB\n", (((hat_stats.trie_pack_capacity * hat_stats.trie_size) * sizeof(char)) / (double)TO_MiB));
  printf("          payload size = %lu bytes\n", PAYLOAD_SIZE_BYTES);
  printf("          trie node size = %u bytes\n", hat_stats.trie_size);
  printf("          trie node min-max range (idx) = %d-%d (%c-%c)\n", MIN_RANGE, MAX_RANGE, (unsigned char)MIN_RANGE, (unsigned char)MAX_RANGE);
  printf("          hash heuristics for long strings:  %u / %u / %u = (min. len for activation/num hash edges/num hash samples)\n\n", HASH_SAMPLE_MIN, HASH_EDGE, HASH_SAMPLES);
  return 0;
}
