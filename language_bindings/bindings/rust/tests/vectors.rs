//
// Project: HAT-trie NG
// Version: 1.0
// File:    vectors.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

use hat_trie::{Error, Payload, HAT_trie};

fn unhex(s: &str) -> Vec<u8> {
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap()).collect()
}

#[test]
fn shared_vectors() {
    let data = std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"), "/../../tests/vectors.tsv")).unwrap();
    let mut ds = HAT_trie::init(2048, 16384).unwrap();
    let mut n = 0;
    for line in data.lines().filter(|l| !l.is_empty() && !l.starts_with('#')) {
        let f: Vec<&str> = line.split('\t').collect();
        let key = unhex(f[1]);
        let b = |ok: bool| if ok { "1".to_string() } else { "0".to_string() };
        let res: Result<String, Error> = match f[0] {
            "insert" => ds.insert(&key, f[2].parse::<u64>().unwrap()).map(b),
            "update" => ds.update(&key, f[2].parse::<u64>().unwrap()).map(b),
            "remove" => ds.remove(&key).map(b),
            _ => ds.search(&key).map(|v| v.map_or("0".to_string(), |v| format!("1:{}", v.0))),
        };
        let got = match res {
            Err(Error::KeyTooLong) | Err(Error::InvalidKey) => "err".to_string(),
            other => other.unwrap(),
        };
        assert_eq!(got, f[3], "{} {:.16}", f[0], f[1]);
        n += 1;
    }
    let buf = b"abcXdef"; // a prefix of a larger buffer
    assert_eq!(ds.insert(&buf[..3], 5u64), Ok(true));
    assert_eq!(ds.search(b"abc"), Ok(Some(Payload(5))));
    let st = ds.get_stats().unwrap();
    assert!(st.hash_slots == 2048 && !st.allocator.is_empty() && !ds.version().is_empty());

    assert!(matches!(HAT_trie::init(1, 16384), Err(Error::InitFailed)));
    assert!(matches!(HAT_trie::init(2048, 1), Err(Error::InitFailed)));
    HAT_trie::init(2048, 8192).unwrap().destroy();
    HAT_trie::init(1024, 16384).unwrap().destroy(); // different hash_slots is fine now

    // payloads: integer, 8-byte string, pointer to memory you manage
    ds.insert(b"p-max", u64::MAX).unwrap();
    assert_eq!(ds.search(b"p-max").unwrap(), Some(Payload(u64::MAX)));
    ds.insert(b"p-str", Payload::from_bytes(*b"12345678")).unwrap();
    assert_eq!(&ds.search(b"p-str").unwrap().unwrap().to_bytes(), b"12345678");
    ds.insert(b"p-short", Payload::from_str_bytes(b"abc").unwrap()).unwrap();
    assert_eq!(&ds.search(b"p-short").unwrap().unwrap().to_bytes(), b"abc\0\0\0\0\0");
    assert!(Payload::from_str_bytes(b"123456789").is_none());
    let mut block = *b"block of memory";
    ds.insert(b"p-ptr", Payload::from_ptr(block.as_mut_ptr())).unwrap();
    let p: *mut u8 = ds.search(b"p-ptr").unwrap().unwrap().as_ptr();
    assert_eq!(unsafe { std::slice::from_raw_parts(p, 5) }, b"block");
    assert_ne!(ds.destroy(), 0);
    println!("rust: {n} vectors OK");
}
