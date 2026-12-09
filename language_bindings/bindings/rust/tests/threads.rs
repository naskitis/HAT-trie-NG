//
// Project: HAT-trie NG
// Version: 1.0
// File:    threads.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

#![cfg(not(hat_single_threaded))]

use hat_trie::HAT_trie;
use std::sync::atomic::{AtomicBool, Ordering};

const NW: u64 = 4;
const NR: u64 = 4;
const KEYS: u64 = 5000;

fn key(t: u64, k: u64) -> Vec<u8> {
    format!("t{}/{}", t, k).into_bytes()
}
fn v1(t: u64, k: u64) -> u64 {
    16 * (t * KEYS + k + 1)
}
fn v2(t: u64, k: u64) -> u64 {
    v1(t, k) + 8
}

#[test]
fn shared_across_threads() {
    if std::env::var("HAT_THREADING").as_deref() == Ok("single") {
        println!("skip   threads: single-threaded build (no locks), a shared handle is not supported");
        return;
    }
    let ds = HAT_trie::new().unwrap();
    let done = AtomicBool::new(false);
    let (ds, done) = (&ds, &done);

    std::thread::scope(|s| {
        let readers: Vec<_> = (0..NR)
            .map(|i| {
                s.spawn(move || {
                    let mut x = i + 1;
                    while !done.load(Ordering::Acquire) {
                        x = x.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
                        let (t, k) = ((x >> 33) % NW, (x >> 40) % KEYS);
                        if let Some(v) = ds.search(&key(t, k)).unwrap() {
                            assert!(v.0 == v1(t, k) || v.0 == v2(t, k), "bad value {} for {} {}", v.0, t, k);
                        }
                    }
                })
            })
            .collect();
        let writers: Vec<_> = (0..NW)
            .map(|t| {
                s.spawn(move || {
                    for k in 0..KEYS {
                        assert!(ds.insert(&key(t, k), v1(t, k)).unwrap());
                    }
                    for k in (1..KEYS).step_by(2) {
                        assert!(ds.update(&key(t, k), v2(t, k)).unwrap());
                    }
                    for k in (0..KEYS).step_by(4) {
                        assert!(ds.remove(&key(t, k)).unwrap());
                    }
                })
            })
            .collect();
        for w in writers {
            w.join().unwrap();
        }
        done.store(true, Ordering::Release);
        for r in readers {
            r.join().unwrap();
        }
    });

    for t in 0..NW {
        for k in 0..KEYS {
            let want = if k % 4 == 0 { None } else if k & 1 == 1 { Some(v2(t, k)) } else { Some(v1(t, k)) };
            assert_eq!(ds.search(&key(t, k)).unwrap().map(|p| p.0), want, "final {} {}", t, k);
        }
    }
    println!("rust: threads OK");
}
