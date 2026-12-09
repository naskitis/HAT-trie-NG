//
// Project: HAT-trie NG
// Version: 1.0
// File:    lib.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

//! HAT-trie NG: a dictionary from byte-string keys (up to `MAX_KEY_LEN`, empty allowed) to
//! 8-byte [`Payload`] words. The C code is compiled in by `build.rs`: nothing to install or link by hand.
//!
//! ```ignore
//! use hat_trie::{HAT_trie, Payload};
//! let mut ds = HAT_trie::new()?;
//! ds.insert(b"foo", 1u64)?;                                   // an integer
//! ds.insert(b"name", Payload::from_bytes(*b"12345678"))?;     // an 8-byte string
//! ds.insert(b"blk", Payload::from_ptr(ptr))?;                 // a pointer you manage
//! assert_eq!(ds.search(b"foo")?, Some(Payload(1)));
//! ```
#![allow(non_camel_case_types, non_snake_case)]

use std::ffi::{c_void, CStr};
use std::fmt;
use std::os::raw::{c_char, c_int};
use std::ptr::NonNull;

mod ffi {
    use super::*;
    #[repr(C)]
    pub struct hat_trie {
        _private: [u8; 0],
    }
    #[repr(C)]
    pub struct hat_stats {
        pub trie_size: u64,
        pub trie_pack_capacity: u64,
        pub hash_slots: u64,
        pub bucket_size_lim: u64,
        pub num_buckets: u64,
        pub num_tries: u64,
        pub max_trie_depth: u64,
        pub allocator: [c_char; 64],
        pub SIMD_details: [c_char; 128],
    }
    extern "C" {
        pub fn hat_new(hash_slots: u32, bucket_size_lim: u32) -> *mut hat_trie;
        pub fn hat_free(t: *mut hat_trie) -> u64;
        pub fn hat_insert(t: *mut hat_trie, key: *const u8, len: usize, value: u64) -> c_int;
        pub fn hat_update(t: *mut hat_trie, key: *const u8, len: usize, value: u64) -> c_int;
        pub fn hat_remove(t: *mut hat_trie, key: *const u8, len: usize) -> c_int;
        pub fn hat_search(t: *mut hat_trie, key: *const u8, len: usize, out: *mut u64) -> c_int;
        pub fn hat_get_stats(t: *mut hat_trie, out: *mut hat_stats) -> c_int;
        pub fn hat_version(t: *mut hat_trie, buf: *mut c_char, cap: usize) -> usize;
    }
}

pub const MAX_KEY_LEN: usize = 32767;

/// The 8-byte word stored after each key. The library never interprets it: it can be an integer, an
/// 8-byte string or a pointer to memory you manage. `u64` converts with `.into()`.
#[derive(Copy, Clone, Debug, PartialEq, Eq, Hash, Default)]
pub struct Payload(pub u64);

impl Payload {
    /// A pointer to memory you manage; you keep it valid for as long as the trie may hand it back.
    pub fn from_ptr<T>(p: *mut T) -> Self {
        Payload(p as usize as u64)
    }
    pub fn as_ptr<T>(self) -> *mut T {
        self.0 as usize as *mut T
    }
    /// The 8 bytes exactly as they sit in memory (native byte order).
    pub fn from_bytes(b: [u8; 8]) -> Self {
        Payload(u64::from_ne_bytes(b))
    }
    pub fn to_bytes(self) -> [u8; 8] {
        self.0.to_ne_bytes()
    }
    /// A string of at most 8 bytes, zero-padded; `None` if longer.
    pub fn from_str_bytes(s: &[u8]) -> Option<Self> {
        if s.len() > 8 {
            return None;
        }
        let mut b = [0u8; 8];
        b[..s.len()].copy_from_slice(s);
        Some(Self::from_bytes(b))
    }
}

impl From<u64> for Payload {
    fn from(v: u64) -> Self {
        Payload(v)
    }
}

#[derive(Debug, PartialEq, Eq)]
pub enum Error {
    OutOfMemory,
    KeyTooLong,
    /// Invalid argument (the shim got a NULL pointer).
    InvalidKey,
    /// `HAT_trie_init` returned false (hash_slots / bucket_size_lim out of range).
    InitFailed,
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(match self {
            Error::OutOfMemory => "out of memory",
            Error::KeyTooLong => "key longer than MAX_KEY_LEN",
            Error::InvalidKey => "invalid argument",
            Error::InitFailed => "HAT_trie_init failed: hash_slots / bucket_size_lim out of range",
        })
    }
}
impl std::error::Error for Error {}

fn check(rc: c_int) -> Result<c_int, Error> {
    match rc {
        r if r >= 0 => Ok(r),
        -1 => Err(Error::OutOfMemory),
        -3 => Err(Error::KeyTooLong),
        _ => Err(Error::InvalidKey),
    }
}

/// The trie's get_stats() report (the C `stat_report`).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Stat_report {
    pub trie_size: u64,
    pub trie_pack_capacity: u64,
    pub hash_slots: u64,
    pub bucket_size_lim: u64,
    pub num_buckets: u64,
    pub num_tries: u64,
    pub max_trie_depth: u64,
    pub allocator: String,
    pub SIMD_details: String,
}

/// Owns one trie. In the default thread-safe build it is `Send + Sync`: methods take `&self`, so one trie can be shared
/// between threads (for example through an `Arc` or `std::thread::scope`). In a single-threaded build
/// (`make THREADING=single`, no locks) it is `Send` only, so the compiler refuses to share it between threads. Searches, `get_stats` and `version` run in parallel; `insert`, `update`
/// and `remove` are exclusive and a pending one blocks new searches (a readers/writers lock inside the C layer).
/// Dropping or `destroy`ing the trie requires that no other thread is still using it, which the borrow rules enforce.
pub struct HAT_trie {
    ptr: NonNull<ffi::hat_trie>,
}

// SAFETY: a handle owns its trie and nothing in it is thread-local, so moving it to another thread is fine in both builds.
unsafe impl Send for HAT_trie {}
// SAFETY: in the thread-safe build every operation goes through the hat_* C API, which serialises access with an internal
// readers/writers lock. The single-threaded build has no lock (build.rs sets cfg `hat_single_threaded`), so it is not Sync.
#[cfg(not(hat_single_threaded))]
unsafe impl Sync for HAT_trie {}

impl HAT_trie {
    /// Library defaults (512 hash slots, bucket limit 8192).
    pub fn new() -> Result<Self, Error> {
        Self::init(0, 0)
    }

    /// `HAT_trie_init`. 0 selects the library default for either argument.
    pub fn init(hash_slots: u32, bucket_size_lim: u32) -> Result<Self, Error> {
        let p = unsafe { ffi::hat_new(hash_slots, bucket_size_lim) };
        NonNull::new(p).map(|ptr| Self { ptr }).ok_or(Error::InitFailed)
    }

    /// `HAT_trie_insert`: `true` if the key was new; an existing key keeps its payload.
    pub fn insert(&self, key: &[u8], payload: impl Into<Payload>) -> Result<bool, Error> {
        let v = payload.into().0;
        check(unsafe { ffi::hat_insert(self.ptr.as_ptr(), key.as_ptr(), key.len(), v) }).map(|r| r == 1)
    }

    /// `HAT_trie_update`: `true` if the key existed.
    pub fn update(&self, key: &[u8], payload: impl Into<Payload>) -> Result<bool, Error> {
        let v = payload.into().0;
        check(unsafe { ffi::hat_update(self.ptr.as_ptr(), key.as_ptr(), key.len(), v) }).map(|r| r == 1)
    }

    /// `HAT_trie_remove`: `true` if the key existed.
    pub fn remove(&self, key: &[u8]) -> Result<bool, Error> {
        check(unsafe { ffi::hat_remove(self.ptr.as_ptr(), key.as_ptr(), key.len()) }).map(|r| r == 1)
    }

    /// `HAT_trie_search`: the stored payload word, if any.
    pub fn search(&self, key: &[u8]) -> Result<Option<Payload>, Error> {
        let mut out = 0u64;
        let r = check(unsafe { ffi::hat_search(self.ptr.as_ptr(), key.as_ptr(), key.len(), &mut out) })?;
        Ok(if r == 1 { Some(Payload(out)) } else { None })
    }

    pub fn get_stats(&self) -> Result<Stat_report, Error> {
        let mut s = std::mem::MaybeUninit::<ffi::hat_stats>::zeroed();
        check(unsafe { ffi::hat_get_stats(self.ptr.as_ptr(), s.as_mut_ptr()) })?;
        let s = unsafe { s.assume_init() };
        let text = |a: &[c_char]| unsafe { CStr::from_ptr(a.as_ptr()) }.to_string_lossy().into_owned();
        Ok(Stat_report {
            trie_size: s.trie_size,
            trie_pack_capacity: s.trie_pack_capacity,
            hash_slots: s.hash_slots,
            bucket_size_lim: s.bucket_size_lim,
            num_buckets: s.num_buckets,
            num_tries: s.num_tries,
            max_trie_depth: s.max_trie_depth,
            allocator: text(&s.allocator),
            SIMD_details: text(&s.SIMD_details),
        })
    }

    pub fn version(&self) -> String {
        let mut buf = vec![0u8; 4096];
        unsafe { ffi::hat_version(self.ptr.as_ptr(), buf.as_mut_ptr() as *mut c_char, buf.len()) };
        let end = buf.iter().position(|&b| b == 0).unwrap_or(buf.len());
        String::from_utf8_lossy(&buf[..end]).into_owned()
    }

    /// `HAT_trie_destroy`: frees the trie and returns its max trie depth. (Dropping also frees it,
    /// discarding the depth.)
    pub fn destroy(self) -> u64 {
        let p = self.ptr.as_ptr();
        std::mem::forget(self);
        unsafe { ffi::hat_free(p) }
    }
}

impl Drop for HAT_trie {
    fn drop(&mut self) {
        unsafe { ffi::hat_free(self.ptr.as_ptr()) };
    }
}

// Keep the c_void import used for documentation of pointer payloads.
#[allow(dead_code)]
type _OpaqueMem = c_void;
