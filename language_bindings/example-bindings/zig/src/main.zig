//
// Project: HAT-trie NG
// Version: 1.0
// File:    main.zig
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// HAT-trie NG hello world (Zig). The C sources are compiled into your program by build.zig: no shared library, no FFI.
// Run:  zig build run      (prints to stderr via std.debug.print)
const std = @import("std");
const hat = @import("hat_trie");

pub fn main() !void {
    var ds = try hat.HAT_trie.init(2048, 16384); // HAT_trie_init(hash_slots, bucket_size_lim); init(0, 0) uses the defaults
    const p = std.debug.print;

    // Keys are plain byte slices, passed to the C code as (pointer, length): no copy, no terminator.
    p("insert apple        -> {}\n", .{try ds.insert("apple", .{ .bits = 1 })}); // true: new key, payload 1
    p("insert apple again  -> {}\n", .{try ds.insert("apple", .{ .bits = 9 })}); // false: already there
    p("search apple        -> {?}\n", .{if (try ds.search("apple")) |x| x.bits else null}); // 1
    p("search pear         -> {?}\n", .{if (try ds.search("pear")) |x| x.bits else null}); // null: not found
    p("update apple        -> {}\n", .{try ds.update("apple", .{ .bits = 2 })}); // true
    p("search apple        -> {?}\n", .{if (try ds.search("apple")) |x| x.bits else null}); // 2
    p("remove apple        -> {}\n", .{try ds.remove("apple")}); // true
    p("search apple        -> {?}\n", .{if (try ds.search("apple")) |x| x.bits else null}); // null
    p("destroy (max depth) -> {d}\n", .{ds.destroy()}); // frees the trie
}
