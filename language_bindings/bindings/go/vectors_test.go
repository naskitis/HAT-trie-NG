//
// Project: HAT-trie NG
// Version: 1.0
// File:    vectors_test.go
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
	"io"
	"os"
	"strconv"
	"strings"
	"testing"
	"unsafe"
)

func TestVectors(t *testing.T) {
	data, err := os.ReadFile("../../tests/vectors.tsv")
	if err != nil {
		t.Fatal(err)
	}
	ds, err := HAT_trie_init(2048, 16384)
	if err != nil {
		t.Fatal(err)
	}
	b := func(ok bool) string {
		if ok {
			return "1"
		}
		return "0"
	}
	n := 0
	for _, line := range strings.Split(string(data), "\n") {
		if line == "" || line[0] == '#' {
			continue
		}
		f := strings.Split(line, "\t")
		key, herr := hex.DecodeString(f[1])
		if herr != nil {
			t.Fatal(herr)
		}
		var got string
		var err error
		switch f[0] {
		case "insert", "update":
			v, _ := strconv.ParseUint(f[2], 10, 64)
			var ok bool
			if f[0] == "insert" {
				ok, err = ds.Insert(key, Payload(v))
			} else {
				ok, err = ds.Update(key, Payload(v))
			}
			got = b(ok)
		case "remove":
			var ok bool
			ok, err = ds.Remove(key)
			got = b(ok)
		case "search":
			v, ok, e := ds.Search(key)
			err = e
			got = "0"
			if ok {
				got = "1:" + strconv.FormatUint(uint64(v), 10)
			}
		}
		if err == ErrKeyTooLong || err == ErrInvalidKey {
			got, err = "err", nil
		}
		if err != nil {
			t.Fatal(err)
		}
		if got != f[3] {
			t.Fatalf("%s %.16s: got %q want %q", f[0], f[1], got, f[3])
		}
		n++
	}

	buf := []byte("abcXdef") // a prefix of a larger buffer
	if ok, err := ds.Insert(buf[:3], 5); !ok || err != nil {
		t.Fatal("subslice insert", ok, err)
	}
	if v, ok, _ := ds.Search([]byte("abc")); !ok || v != Payload(5) {
		t.Fatal("subslice search")
	}
	st, err := ds.Get_stats()
	if err != nil || st.Hash_slots != 2048 || st.Allocator == "" || ds.Version() == "" {
		t.Fatalf("stats/version: %+v %v", st, err)
	}

	for _, bad := range [][2]uint32{{1, 16384}, {2048, 1}} {
		if _, err := HAT_trie_init(bad[0], bad[1]); err == nil {
			t.Fatalf("init %v should fail", bad)
		}
	}
	if x, err := HAT_trie_init(2048, 8192); err != nil {
		t.Fatal(err)
	} else {
		x.Destroy()
	}
	if x, err := HAT_trie_init(1024, 16384); err != nil { // different hash_slots is fine now
		t.Fatal(err)
	} else {
		x.Destroy()
	}

	// payloads: integer, 8-byte string, pointer to memory you manage
	ds.Insert([]byte("p-max"), Payload(1<<64-1))
	if v, _, _ := ds.Search([]byte("p-max")); v != Payload(1<<64-1) {
		t.Fatal("max payload")
	}
	ps, _ := Payload_from_string("12345678")
	ds.Insert([]byte("p-str"), ps)
	pv, _, _ := ds.Search([]byte("p-str"))
	if pb := pv.Bytes(); string(pb[:]) != "12345678" {
		t.Fatal("8-byte string")
	}
	if _, err := Payload_from_string("123456789"); err != ErrPayloadTooLong {
		t.Fatal("long string")
	}
	block := []byte("block of memory")
	ds.Insert([]byte("p-ptr"), Payload_from_pointer(unsafe.Pointer(&block[0])))
	v, _, _ := ds.Search([]byte("p-ptr"))
	if got := unsafe.Slice((*byte)(v.Pointer()), 5); string(got) != "block" {
		t.Fatal("pointer payload")
	}
	if ds.Destroy() == 0 || ds.Destroy() != 0 {
		t.Fatal("destroy depth")
	}
	t.Logf("go: %d vectors OK", n)
}

// ---- random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
type rec struct {
	key    []byte
	p1, p2 Payload
}

func records(t *testing.T, kind string, fn func(i int, r rec)) {
	path := os.Getenv("HAT_TRIE_RANDOM")
	if path == "" {
		path = "../../tests/data/random.tsv"
	}
	f, err := os.Open(path)
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	rd := bufio.NewReader(f)
	i := 0
	for {
		line, err := rd.ReadString('\n')
		if len(line) > 0 {
			p := strings.Split(strings.TrimRight(line, "\n"), "\t")
			if p[0] == kind {
				key, _ := hex.DecodeString(p[1])
				a, _ := strconv.ParseUint(p[2], 10, 64)
				b, _ := strconv.ParseUint(p[3], 10, 64)
				fn(i, rec{key, Payload(a), Payload(b)})
				i++
			}
		}
		if err == io.EOF {
			return
		}
		if err != nil {
			t.Fatal(err)
		}
	}
}

func TestRandomWorkload(t *testing.T) {
	path := os.Getenv("HAT_TRIE_RANDOM")
	if path == "" {
		path = "../../tests/data/random.tsv"
	}
	if _, err := os.Stat(path); err != nil {
		t.Skip("random workload skipped (run tests/gen_random.py)")
	}
	must := func(ok bool, err error, want bool, what string) {
		if err != nil || ok != want {
			t.Fatalf("%s: got %v (err %v), want %v", what, ok, err, want)
		}
	}
	for _, cfg := range [][2]uint32{{512, 16}, {2048, 16384}} {
		ds, err := HAT_trie_init(cfg[0], cfg[1])
		if err != nil {
			t.Fatal(err)
		}
		n := 0
		records(t, "P", func(_ int, r rec) { ok, e := ds.Insert(r.key, r.p1); must(ok, e, true, "insert"); n++ })
		records(t, "P", func(_ int, r rec) {
			v, ok, e := ds.Search(r.key)
			if e != nil || !ok || v != r.p1 {
				t.Fatal("search")
			}
			ok, e = ds.Insert(r.key, r.p1+1)
			must(ok, e, false, "insert overwrote")
			if v, _, _ := ds.Search(r.key); v != r.p1 {
				t.Fatal("insert changed payload")
			}
		})
		records(t, "P", func(_ int, r rec) {
			ok, e := ds.Update(r.key, r.p2)
			must(ok, e, true, "update")
			if v, _, _ := ds.Search(r.key); v != r.p2 {
				t.Fatal("update")
			}
		})
		records(t, "A", func(_ int, r rec) {
			if _, ok, _ := ds.Search(r.key); ok {
				t.Fatal("absent key found")
			}
			ok, e := ds.Update(r.key, 1)
			must(ok, e, false, "update absent")
			ok, e = ds.Remove(r.key)
			must(ok, e, false, "remove absent")
		})
		records(t, "P", func(i int, r rec) {
			if i%2 == 0 {
				ok, e := ds.Remove(r.key)
				must(ok, e, true, "remove even")
			}
		})
		records(t, "P", func(i int, r rec) {
			v, ok, _ := ds.Search(r.key)
			if i%2 == 0 && ok || i%2 == 1 && (!ok || v != r.p2) {
				t.Fatal("search after remove")
			}
		})
		records(t, "P", func(i int, r rec) { ok, e := ds.Remove(r.key); must(ok, e, i%2 == 1, "second remove") })
		records(t, "P", func(_ int, r rec) {
			if _, ok, _ := ds.Search(r.key); ok {
				t.Fatal("found after all removed")
			}
		})
		if st, _ := ds.Get_stats(); st.Hash_slots != uint64(cfg[0]) {
			t.Fatal("stats")
		}
		ds.Destroy()
		t.Logf("go: random workload OK (%d keys, config %v)", n, cfg)
	}
}
