/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    bench_c.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * This file is part of HAT-trie NG.
 *
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 */

/* Baseline: the C shim called directly (what every binding is trying to approach).
 * cc -O3 -std=c11 -pthread -I.. -I../capi bench_c.c ../capi/hat_trie_capi.c ../capi/hat_trie_ts.c ../nikolas_askitis_hat_trie_ng.c -o bench_c && ./bench_c ../tests/data/random.tsv */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "hat_trie_capi.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "../tests/data/random.tsv", "r");
    if (!f) { perror("open"); return 1; }
    enum { MAXK = 10000 };
    static unsigned char *keys[MAXK]; static size_t lens[MAXK]; int n = 0;
    char *line = malloc(8192); 
    while (n < MAXK && fgets(line, 8192, f)) {
        if (line[0] != 'P') continue;
        char *hex = strchr(line, '\t') + 1; char *end = strchr(hex, '\t'); size_t hl = end - hex;
        keys[n] = malloc(hl / 2 + 1); lens[n] = hl / 2;
        for (size_t i = 0; i < hl / 2; i++) { unsigned v; sscanf(hex + 2 * i, "%2x", &v); keys[n][i] = (unsigned char)v; }
        keys[n][lens[n]] = 0; n++;
    }
    /* Best of ROUNDS rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then
     * PASSES timed passes over the keys. The best round is reported: a single ~30 ms run is too noisy to compare
     * bindings that differ by a few nanoseconds. */
    enum { ROUNDS = 5, PASSES = 100 };
    double ins = 1e300, sea = 1e300; uint64_t v, sum = 0;
    for (int round = 0; round < ROUNDS; round++) {
        hat_trie *t = hat_new(2048, 16384);
        double t0 = now();
        for (int i = 0; i < n; i++) hat_insert(t, keys[i], lens[i], (uint64_t)i + 1);
        double i1 = now() - t0;
        for (int i = 0; i < n; i++) { hat_search(t, keys[i], lens[i], &v); sum += v; }
        sum = 0; t0 = now();
        for (int r = 0; r < PASSES; r++) for (int i = 0; i < n; i++) { hat_search(t, keys[i], lens[i], &v); sum += v; }
        double s1 = now() - t0;
        hat_free(t);
        if (i1 < ins) ins = i1;
        if (s1 < sea) sea = s1;
    }
    printf("c        insert %7.0f ns/op   search %7.0f ns/op   (checksum %llu)\n", ins / n * 1e9, sea / ((double)PASSES * n) * 1e9, (unsigned long long)sum);
    return 0;
}
