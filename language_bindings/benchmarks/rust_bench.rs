//
// Project: HAT-trie NG
// Version: 1.0
// File:    rust_bench.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

use hat_trie::HAT_trie;
use std::io::{BufRead, BufReader};
use std::time::Instant;
// Best of ROUNDS rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then PASSES timed passes.
const ROUNDS: usize = 5;
const PASSES: usize = 100;
fn main() {
    let path = std::env::args().nth(1).unwrap_or("../tests/data/random.tsv".into());
    let mut keys: Vec<Vec<u8>> = Vec::new();
    for l in BufReader::new(std::fs::File::open(path).unwrap()).lines() {
        let l = l.unwrap();
        if l.starts_with('P') && keys.len() < 10000 {
            let h = l.split('\t').nth(1).unwrap();
            keys.push((0..h.len()).step_by(2).map(|i| u8::from_str_radix(&h[i..i + 2], 16).unwrap()).collect());
        }
    }
    let (mut ins, mut sea, mut sink) = (f64::MAX, f64::MAX, 0u64);
    for _ in 0..ROUNDS {
        let ds = HAT_trie::init(2048, 16384).unwrap();
        let t0 = Instant::now();
        for (i, k) in keys.iter().enumerate() { ds.insert(k, (i + 1) as u64).unwrap(); }
        ins = ins.min(t0.elapsed().as_nanos() as f64 / keys.len() as f64);
        for k in &keys { sink = sink.wrapping_add(ds.search(k).unwrap().unwrap().0); }
        let t0 = Instant::now();
        for _ in 0..PASSES { for k in &keys { sink = sink.wrapping_add(ds.search(k).unwrap().unwrap().0); } }
        sea = sea.min(t0.elapsed().as_nanos() as f64 / (PASSES as f64 * keys.len() as f64));
        ds.destroy();
    }
    println!("rust     insert {:7.0} ns/op   search {:7.0} ns/op   (extern \"C\", static) {}", ins, sea, sink & 1);
}
