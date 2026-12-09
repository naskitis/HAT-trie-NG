//
// Project: HAT-trie NG
// Version: 1.0
// File:    go_bench_test.go
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

package hat_trie

import (
	"bufio"
	"encoding/hex"
	"os"
	"strings"
	"testing"
	"time"
	"fmt"
)

func TestBenchmark(t *testing.T) {
	f, _ := os.Open("../../tests/data/random.tsv")
	defer f.Close()
	var keys [][]byte
	sc := bufio.NewScanner(f)
	sc.Buffer(make([]byte, 1<<20), 1<<20)
	for sc.Scan() && len(keys) < 10000 {
		if l := sc.Text(); l[0] == 'P' {
			k, _ := hex.DecodeString(strings.Split(l, "\t")[1])
			keys = append(keys, k)
		}
	}
	// Best of rounds rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then passes timed passes.
	const rounds, passes = 5, 100
	ins, sea := 1e300, 1e300
	var sink Payload
	for round := 0; round < rounds; round++ {
		ds, _ := HAT_trie_init(2048, 16384)
		t0 := time.Now()
		for i, k := range keys { ds.Insert(k, Payload(i+1)) }
		if v := float64(time.Since(t0).Nanoseconds()) / float64(len(keys)); v < ins { ins = v }
		for _, k := range keys { v, _, _ := ds.Search(k); sink += v }
		t0 = time.Now()
		for r := 0; r < passes; r++ { for _, k := range keys { v, _, _ := ds.Search(k); sink += v } }
		if v := float64(time.Since(t0).Nanoseconds()) / (passes * float64(len(keys))); v < sea { sea = v }
		ds.Destroy()
	}
	fmt.Printf("go       insert %7.0f ns/op   search %7.0f ns/op   (cgo) %d\n", ins, sea, sink&1)
}
