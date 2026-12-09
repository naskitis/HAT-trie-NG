//
// Project: HAT-trie NG
// Version: 1.0
// File:    main.go
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG hello world (Go). The C sources are compiled in by cgo, so there is no shared library to ship.
//
// Copy into your own project: bindings/go/  (hat_trie.go, go.mod and the .c/.h files that `make bindings` staged).
// Run:  go run .   (needs a C compiler)
package main

import (
	"fmt"

	"hat_trie"
)

func main() {
	ds, err := hat_trie.HAT_trie_init(2048, 16384) // HAT_trie_init(hash_slots, bucket_size_lim); 0, 0 uses the defaults
	if err != nil {
		panic(err)
	}

	ok, _ := ds.Insert([]byte("apple"), 1)
	fmt.Println("insert apple        ->", ok) // true: new key, payload 1
	ok, _ = ds.Insert([]byte("apple"), 9)
	fmt.Println("insert apple again  ->", ok) // false: already there, payload unchanged
	p, found, _ := ds.Search([]byte("apple"))
	fmt.Println("search apple        ->", p, found) // 1 true
	p, found, _ = ds.Search([]byte("pear"))
	fmt.Println("search pear         ->", p, found) // 0 false: not found
	ok, _ = ds.Update([]byte("apple"), 2)
	fmt.Println("update apple        ->", ok) // true
	p, found, _ = ds.Search([]byte("apple"))
	fmt.Println("search apple        ->", p, found) // 2 true
	ok, _ = ds.Remove([]byte("apple"))
	fmt.Println("remove apple        ->", ok) // true
	_, found, _ = ds.Search([]byte("apple"))
	fmt.Println("search apple        ->", found) // false
	fmt.Println("destroy (max depth) ->", ds.Destroy())
}
