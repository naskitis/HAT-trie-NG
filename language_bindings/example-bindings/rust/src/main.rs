//
// Project: HAT-trie NG
// Version: 1.0
// File:    main.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG hello world (Rust).   Run:  cargo run
use hat_trie::HAT_trie;

fn main() -> Result<(), hat_trie::Error> {
    let mut ds = HAT_trie::init(2048, 16384)?; // HAT_trie_init(hash_slots, bucket_size_lim); HAT_trie::new() uses the defaults

    println!("insert apple        -> {:?}", ds.insert(b"apple", 1u64)?); // true: new key, payload 1
    println!("insert apple again  -> {:?}", ds.insert(b"apple", 9u64)?); // false: already there
    println!("search apple        -> {:?}", ds.search(b"apple")?); // Some(Payload(1))
    println!("search pear         -> {:?}", ds.search(b"pear")?); // None: not found
    println!("update apple        -> {:?}", ds.update(b"apple", 2u64)?); // true
    println!("search apple        -> {:?}", ds.search(b"apple")?); // Some(Payload(2))
    println!("remove apple        -> {:?}", ds.remove(b"apple")?); // true
    println!("search apple        -> {:?}", ds.search(b"apple")?); // None
    println!("destroy (max depth) -> {}", ds.destroy()); // frees the trie (dropping it also does)
    Ok(())
}
