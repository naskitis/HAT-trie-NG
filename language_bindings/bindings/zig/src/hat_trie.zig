//
// Project: HAT-trie NG
// Version: 1.0
// File:    hat_trie.zig
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

//! HAT-trie NG dictionary for Zig: byte-slice keys (up to `max_key_len`, empty allowed) to 8-byte `Payload` words.
//!
//!     const hat = @import("hat_trie");
//!     var ds = try hat.HAT_trie.init(2048, 16384);
//!     defer _ = ds.destroy();
//!     _ = try ds.insert("apple", .{ .bits = 1 });        // true: new key
//!     const p = try ds.search("apple");                  // ?Payload
//!
//! Keys are plain `[]const u8` slices, passed to the C code as (pointer, length) with no copy and no terminator.
//! A handle is thread-safe (searches run in parallel, insert/update/remove are exclusive); do not deinit it while other threads use it.
const std = @import("std");
pub const c = @import("c"); // the translated hat_trie_capi.h (see build.zig)

pub const max_key_len: usize = c.HAT_MAX_KEY_LEN;

pub const Error = error{ OutOfMemory, KeyTooLong, InvalidArgument, InitFailed };

fn check(rc: c_int) Error!c_int {
    if (rc >= 0) return rc;
    if (rc == c.HAT_ENOMEM) return error.OutOfMemory;
    if (rc == c.HAT_ETOOLONG) return error.KeyTooLong;
    return error.InvalidArgument;
}

/// The 8-byte word stored after each key. The library never interprets it: it can be an integer, an 8-byte
/// string, or a pointer to memory you manage.
pub const Payload = struct {
    bits: u64,

    pub const null_payload: Payload = .{ .bits = 0 };

    pub fn fromPointer(p: anytype) Payload {
        return .{ .bits = @intFromPtr(p) };
    }

    /// At most 8 bytes, zero-padded, laid out as in memory (native byte order).
    pub fn fromBytes(b: []const u8) error{PayloadTooLong}!Payload {
        if (b.len > 8) return error.PayloadTooLong;
        var w: [8]u8 = @splat(0);
        @memcpy(w[0..b.len], b);
        return .{ .bits = @bitCast(w) };
    }

    pub fn toBytes(self: Payload) [8]u8 {
        return @bitCast(self.bits);
    }

    /// The payload as a pointer; the memory is yours to manage and keep alive.
    pub fn toPointer(self: Payload, comptime T: type) ?*T {
        return @ptrFromInt(self.bits);
    }
};

/// The C `stat_report` (`max_trie_depth` is also returned by `destroy`).
pub const Stat_report = struct {
    trie_size: u64,
    trie_pack_capacity: u64,
    hash_slots: u64,
    bucket_size_lim: u64,
    num_buckets: u64,
    num_tries: u64,
    max_trie_depth: u64,
    allocator: [64]u8,
    SIMD_details: [128]u8,

    pub fn allocator_name(self: *const Stat_report) []const u8 {
        return std.mem.sliceTo(&self.allocator, 0);
    }
    pub fn simd_details(self: *const Stat_report) []const u8 {
        return std.mem.sliceTo(&self.SIMD_details, 0);
    }
};

pub const HAT_trie = struct {
    h: *c.hat_trie,

    /// HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit).
    pub fn init(hash_slots: u32, bucket_size_lim: u32) Error!HAT_trie {
        const h = c.hat_new(hash_slots, bucket_size_lim) orelse return error.InitFailed;
        return .{ .h = h };
    }

    /// HAT_trie_destroy: frees the trie and returns its max trie depth. The handle must not be used afterwards.
    pub fn destroy(self: *HAT_trie) u64 {
        const depth = c.hat_free(self.h);
        self.* = undefined;
        return depth;
    }

    /// HAT_trie_insert: true if the key was new; an existing key keeps its payload.
    pub fn insert(self: HAT_trie, key: []const u8, payload: Payload) Error!bool {
        if (key.len > max_key_len) return error.KeyTooLong;
        return (try check(c.hat_insert(self.h, key.ptr, key.len, payload.bits))) == 1;
    }

    /// HAT_trie_update: true if the key existed and was updated.
    pub fn update(self: HAT_trie, key: []const u8, payload: Payload) Error!bool {
        if (key.len > max_key_len) return error.KeyTooLong;
        return (try check(c.hat_update(self.h, key.ptr, key.len, payload.bits))) == 1;
    }

    /// HAT_trie_remove: true if the key existed and was removed.
    pub fn remove(self: HAT_trie, key: []const u8) Error!bool {
        if (key.len > max_key_len) return error.KeyTooLong;
        return (try check(c.hat_remove(self.h, key.ptr, key.len))) == 1;
    }

    /// HAT_trie_search: the stored payload word, or null if the key is absent.
    pub fn search(self: HAT_trie, key: []const u8) Error!?Payload {
        if (key.len > max_key_len) return error.KeyTooLong;
        var out: u64 = 0;
        if ((try check(c.hat_search(self.h, key.ptr, key.len, &out))) == 0) return null;
        return .{ .bits = out };
    }

    /// HAT_trie_get_stats.
    pub fn get_stats(self: HAT_trie) Error!Stat_report {
        var s: c.hat_stats = undefined;
        _ = try check(c.hat_get_stats(self.h, &s));
        return .{
            .trie_size = s.trie_size,
            .trie_pack_capacity = s.trie_pack_capacity,
            .hash_slots = s.hash_slots,
            .bucket_size_lim = s.bucket_size_lim,
            .num_buckets = s.num_buckets,
            .num_tries = s.num_tries,
            .max_trie_depth = s.max_trie_depth,
            .allocator = s.allocator,
            .SIMD_details = s.SIMD_details,
        };
    }

    /// HAT_trie_version: the version string, written into `buf` (truncated if it does not fit).
    pub fn version(self: HAT_trie, buf: []u8) []const u8 {
        const n = c.hat_version(self.h, buf.ptr, buf.len);
        return buf[0..@min(n, buf.len -| 1)];
    }
};

test {
    _ = @import("tests.zig");
}
