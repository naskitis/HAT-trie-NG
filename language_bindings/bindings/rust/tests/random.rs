//
// Project: HAT-trie NG
// Version: 1.0
// File:    random.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

use hat_trie::{Payload, HAT_trie};
use std::io::{BufRead, BufReader};

fn unhex(s: &str) -> Vec<u8> {
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap()).collect()
}

/// Streams the records of one kind from tests/data/random.tsv: (index, key, payload1, payload2).
fn records(path: &str, kind: &str) -> impl Iterator<Item = (usize, Vec<u8>, u64, u64)> {
    let kind = kind.to_string();
    BufReader::new(std::fs::File::open(path).unwrap())
        .lines()
        .map(|l| l.unwrap())
        .filter_map(move |l| {
            let f: Vec<&str> = l.split('\t').collect();
            (f[0] == kind).then(|| (unhex(f[1]), f[2].parse().unwrap(), f[3].parse().unwrap()))
        })
        .enumerate()
        .map(|(i, (k, a, b))| (i, k, a, b))
}

#[test]
fn random_workload() {
    let path = std::env::var("HAT_TRIE_RANDOM")
        .unwrap_or_else(|_| concat!(env!("CARGO_MANIFEST_DIR"), "/../../tests/data/random.tsv").to_string());
    if !std::path::Path::new(&path).exists() {
        println!("rust: random workload skipped (run tests/gen_random.py)");
        return;
    }
    for (slots, limit) in [(512u32, 16u32), (2048, 16384)] {
        let mut ds = HAT_trie::init(slots, limit).unwrap();
        let mut n = 0;
        for (_, k, p1, _) in records(&path, "P") {
            assert_eq!(ds.insert(&k, p1), Ok(true));
            n += 1;
        }
        for (_, k, p1, _) in records(&path, "P") {
            assert_eq!(ds.search(&k), Ok(Some(Payload(p1))));
            assert_eq!(ds.insert(&k, p1 + 1), Ok(false)); // insert never overwrites
            assert_eq!(ds.search(&k), Ok(Some(Payload(p1))));
        }
        for (_, k, _, p2) in records(&path, "P") {
            assert_eq!(ds.update(&k, p2), Ok(true));
            assert_eq!(ds.search(&k), Ok(Some(Payload(p2))));
        }
        for (_, k, _, _) in records(&path, "A") {
            assert_eq!(ds.search(&k), Ok(None));
            assert_eq!(ds.update(&k, 1u64), Ok(false));
            assert_eq!(ds.remove(&k), Ok(false));
        }
        for (i, k, _, _) in records(&path, "P") {
            if i % 2 == 0 {
                assert_eq!(ds.remove(&k), Ok(true));
            }
        }
        for (i, k, _, p2) in records(&path, "P") {
            assert_eq!(ds.search(&k), Ok(if i % 2 == 0 { None } else { Some(Payload(p2)) }));
        }
        for (i, k, _, _) in records(&path, "P") {
            assert_eq!(ds.remove(&k), Ok(i % 2 == 1));
        }
        for (_, k, _, _) in records(&path, "P") {
            assert_eq!(ds.search(&k), Ok(None));
        }
        assert_eq!(ds.get_stats().unwrap().hash_slots, slots as u64);
        ds.destroy();
        println!("rust: random workload OK ({n} keys, slots {slots} limit {limit})");
    }
}
