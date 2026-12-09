// Project: HAT-trie NG
// Version: 1.0
// File:    Makefile
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

//! C ABI around blart::TreeMap so the C benchmark harness can call it.
//! Keys are NUL-terminated strings (blart needs keys that are not prefixes of each other,
//! and CString includes the terminator). The tree owns a copy of every key it stores.
use blart::TreeMap;
use std::ffi::{c_int, CStr, CString};

pub struct Map(TreeMap<CString, usize>);

#[no_mangle]
pub extern "C" fn blart_new() -> *mut Map {
    Box::into_raw(Box::new(Map(TreeMap::new())))
}

/// key[len] must be NUL and key must not contain other NULs. Returns 1 if the key was new, 0 if it existed.
#[no_mangle]
pub unsafe extern "C" fn blart_insert(m: *mut Map, key: *const u8, len: usize, value: usize) -> c_int {
    let k = CStr::from_bytes_with_nul_unchecked(std::slice::from_raw_parts(key, len + 1));
    match (*m).0.insert(k.to_owned(), value) {
        None => 1,
        Some(_) => 0,
    }
}

/// Returns 1 if found (payload stored to *out if out is non-null), else 0.
#[no_mangle]
pub unsafe extern "C" fn blart_get(m: *const Map, key: *const u8, len: usize, out: *mut usize) -> c_int {
    let k = CStr::from_bytes_with_nul_unchecked(std::slice::from_raw_parts(key, len + 1));
    match (*m).0.get(k) {
        Some(v) => {
            if !out.is_null() {
                *out = *v;
            }
            1
        }
        None => 0,
    }
}

/// Returns 1 if the key existed and was removed, otherwise 0.
#[no_mangle]
pub unsafe extern "C" fn blart_remove(
    m: *mut Map,
    key: *const u8,
    len: usize,
) -> c_int {
    let k = CStr::from_bytes_with_nul_unchecked(
        std::slice::from_raw_parts(key, len + 1)
    );

    match (*m).0.remove(k) {
        Some(_) => 1,
        None => 0,
    }
}

#[no_mangle]
pub unsafe extern "C" fn blart_len(m: *const Map) -> usize {
    (*m).0.len()
}
