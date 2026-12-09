//
// Project: HAT-trie NG
// Version: 1.0
// File:    Example.java
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG hello world (Java 22+).
//
// Copy into your own project: bindings/java/dist/hat_trie.jar  (classes plus the bundled native library),
// and put it on the classpath. `make bindings` builds the jar when a JDK >= 22 is installed.
//
// Run:  java --enable-native-access=ALL-UNNAMED -cp ../../bindings/java/dist/hat_trie.jar Example.java
import hat_trie.HAT_trie;
import hat_trie.Payload;

public class Example {
    public static void main(String[] args) {
        HAT_trie ds = new HAT_trie(2048, 16384);   // HAT_trie_init(hash_slots, bucket_size_lim); new HAT_trie() uses the defaults

        System.out.println("insert apple        -> " + ds.insert("apple", Payload.of(1)));   // true: new key, payload 1
        System.out.println("insert apple again  -> " + ds.insert("apple", Payload.of(9)));   // false: already there
        System.out.println("search apple        -> " + ds.search("apple"));                  // Optional[Payload[bits=1]]
        System.out.println("search pear         -> " + ds.search("pear"));                   // Optional.empty: not found
        System.out.println("update apple        -> " + ds.update("apple", Payload.of(2)));   // true
        System.out.println("search apple        -> " + ds.search("apple"));                  // Optional[Payload[bits=2]]
        System.out.println("remove apple        -> " + ds.remove("apple"));                  // true
        System.out.println("search apple        -> " + ds.search("apple"));                  // Optional.empty
        System.out.println("destroy (max depth) -> " + ds.destroy());                        // frees the trie (try-with-resources does this too)
    }
}
