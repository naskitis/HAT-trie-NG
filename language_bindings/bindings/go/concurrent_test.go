//
// Project: HAT-trie NG
// Version: 1.0
// File:    concurrent_test.go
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
	"fmt"
	"os"
	"sync"
	"sync/atomic"
	"testing"
)

// Goroutines share one trie: writers own disjoint key sets, readers may only ever see "absent", the first value or
// the second value of a key.
func TestConcurrent(t *testing.T) {
	if os.Getenv("HAT_THREADING") == "single" {
		t.Skip("single-threaded build (no locks): a shared handle is not supported")
	}
	const nw, nr, keys = 4, 4, 5000
	ds, err := HAT_trie_init(0, 0)
	if err != nil {
		t.Fatal(err)
	}
	key := func(w, k int) []byte { return []byte(fmt.Sprintf("t%d/%d", w, k)) }
	v1 := func(w, k int) Payload { return Payload(16 * (w*keys + k + 1)) }
	v2 := func(w, k int) Payload { return v1(w, k) + 8 }

	var done atomic.Bool
	var errs atomic.Int64
	var rw, ww sync.WaitGroup
	for i := 0; i < nr; i++ {
		rw.Add(1)
		go func(seed uint64) {
			defer rw.Done()
			x := seed
			for !done.Load() {
				x = x*6364136223846793005 + 1442695040888963407
				w, k := int((x>>33)%nw), int((x>>40)%keys)
				v, ok, err := ds.Search(key(w, k))
				if err != nil || (ok && v != v1(w, k) && v != v2(w, k)) {
					errs.Add(1)
				}
			}
		}(uint64(i + 1))
	}
	for w := 0; w < nw; w++ {
		ww.Add(1)
		go func(w int) {
			defer ww.Done()
			for k := 0; k < keys; k++ {
				if ok, err := ds.Insert(key(w, k), v1(w, k)); err != nil || !ok {
					errs.Add(1)
				}
			}
			for k := 1; k < keys; k += 2 {
				if ok, err := ds.Update(key(w, k), v2(w, k)); err != nil || !ok {
					errs.Add(1)
				}
			}
			for k := 0; k < keys; k += 4 {
				if ok, err := ds.Remove(key(w, k)); err != nil || !ok {
					errs.Add(1)
				}
			}
		}(w)
	}
	ww.Wait()
	done.Store(true)
	rw.Wait()
	if n := errs.Load(); n != 0 {
		t.Fatalf("%d concurrent errors", n)
	}
	for w := 0; w < nw; w++ {
		for k := 0; k < keys; k++ {
			v, ok, err := ds.Search(key(w, k))
			switch {
			case err != nil:
				t.Fatal(err)
			case k%4 == 0 && ok:
				t.Fatalf("final: %d/%d should be removed", w, k)
			case k%4 != 0 && (!ok || (k&1 == 1 && v != v2(w, k)) || (k&1 == 0 && v != v1(w, k))):
				t.Fatalf("final: %d/%d wrong (%v, %d)", w, k, ok, v)
			}
		}
	}
	ds.Destroy()
	t.Log("go: concurrent OK")
}
