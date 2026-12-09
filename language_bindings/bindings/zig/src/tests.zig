//
// Project: HAT-trie NG
// Version: 1.0
// File:    tests.zig
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// Runs ../../tests/vectors.tsv and the streamed random workload (tests/data/random.tsv) against the binding.
const std = @import("std");
const hat = @import("hat_trie.zig");
const libc = @import("libc"); // translated stdio.h / stdlib.h (see build.zig)

const vectors_path = "../../tests/vectors.tsv";
const random_default = "../../tests/data/random.tsv";

var line_buf: [80000]u8 = undefined;
var key_buf: [40000]u8 = undefined;

const Rec = struct { kind: u8, key: []const u8, p1: u64, p2: u64 };

/// Streams a file line by line (never loads it whole) and calls `cb(ctx, index_within_kind, record)`.
fn each(path: [*:0]const u8, kind: u8, ctx: anytype, comptime cb: anytype) !void {
    const f = libc.fopen(path, "r") orelse return error.FileNotFound;
    defer _ = libc.fclose(f);
    var idx: usize = 0;
    while (libc.fgets(&line_buf, line_buf.len, f) != null) {
        const line = std.mem.trimEnd(u8, std.mem.sliceTo(&line_buf, 0), "\n");
        var it = std.mem.splitScalar(u8, line, '\t');
        const k = it.next().?;
        if (k.len != 1 or k[0] != kind) continue;
        const hex = it.next().?;
        const key = try std.fmt.hexToBytes(&key_buf, hex);
        const p1 = try std.fmt.parseInt(u64, it.next().?, 10);
        const p2 = try std.fmt.parseInt(u64, it.next().?, 10);
        try cb(ctx, idx, Rec{ .kind = kind, .key = key, .p1 = p1, .p2 = p2 });
        idx += 1;
    }
}

test "shared vectors" {
    const ds = try hat.HAT_trie.init(2048, 16384);
    var d = ds;
    defer _ = d.destroy();

    const f = libc.fopen(vectors_path, "r") orelse return error.FileNotFound;
    defer _ = libc.fclose(f);
    var n: usize = 0;
    while (libc.fgets(&line_buf, line_buf.len, f) != null) {
        const line = std.mem.trimEnd(u8, std.mem.sliceTo(&line_buf, 0), "\n");
        if (line.len == 0 or line[0] == '#') continue;
        var it = std.mem.splitScalar(u8, line, '\t');
        const op = it.next().?;
        const key = try std.fmt.hexToBytes(&key_buf, it.next().?);
        const arg = it.next().?;
        const expect = it.next().?;
        var got_buf: [40]u8 = undefined;
        const got: []const u8 = blk: {
            if (std.mem.eql(u8, op, "insert") or std.mem.eql(u8, op, "update")) {
                const pl: hat.Payload = .{ .bits = try std.fmt.parseInt(u64, arg, 10) };
                const r = if (op[0] == 'i') ds.insert(key, pl) else ds.update(key, pl);
                break :blk if (r) |ok| (if (ok) "1" else "0") else |_| "err";
            } else if (std.mem.eql(u8, op, "remove")) {
                break :blk if (ds.remove(key)) |ok| (if (ok) "1" else "0") else |_| "err";
            } else {
                const r = ds.search(key) catch break :blk "err";
                break :blk if (r) |p| try std.fmt.bufPrint(&got_buf, "1:{d}", .{p.bits}) else "0";
            }
        };
        std.testing.expectEqualStrings(expect, got) catch |e| {
            std.debug.print("{s} {s}: got {s}, want {s}\n", .{ op, it.rest(), got, expect });
            return e;
        };
        n += 1;
    }
    std.debug.print("zig: {d} vectors OK\n", .{n});
}

test "payloads: integer, 8-byte string, pointer" {
    var ds = try hat.HAT_trie.init(0, 0);
    defer _ = ds.destroy();
    _ = try ds.insert("max", .{ .bits = std.math.maxInt(u64) });
    try std.testing.expectEqual(@as(u64, std.math.maxInt(u64)), (try ds.search("max")).?.bits);
    _ = try ds.insert("str", try hat.Payload.fromBytes("12345678"));
    try std.testing.expectEqualStrings("12345678", &(try ds.search("str")).?.toBytes());
    try std.testing.expectError(error.PayloadTooLong, hat.Payload.fromBytes("123456789"));
    var block: [16]u8 = "block of memory\x00".*;
    _ = try ds.insert("ptr", hat.Payload.fromPointer(&block));
    const p = (try ds.search("ptr")).?.toPointer(u8).?;
    const bytes: [*]const u8 = @ptrCast(p);
    try std.testing.expectEqualStrings("block", bytes[0..5]);
    try std.testing.expect((try ds.search("nope")) == null);
    const st = try ds.get_stats();
    try std.testing.expect(st.hash_slots == 512 and st.allocator_name().len > 0);
    var vb: [64]u8 = undefined;
    try std.testing.expect(ds.version(&vb).len > 0);
    try std.testing.expectError(error.InitFailed, hat.HAT_trie.init(1, 16384));
    try std.testing.expectError(error.InitFailed, hat.HAT_trie.init(2048, 1));
}

const Ctx = struct { ds: hat.HAT_trie, count: usize = 0 };

fn doInsert(c: *Ctx, _: usize, r: Rec) !void {
    try std.testing.expect(try c.ds.insert(r.key, .{ .bits = r.p1 }));
    c.count += 1;
}
fn doSearchAndDup(c: *Ctx, _: usize, r: Rec) !void {
    try std.testing.expectEqual(r.p1, (try c.ds.search(r.key)).?.bits);
    try std.testing.expect(!(try c.ds.insert(r.key, .{ .bits = r.p1 +% 1 }))); // insert never overwrites
    try std.testing.expectEqual(r.p1, (try c.ds.search(r.key)).?.bits);
}
fn doUpdate(c: *Ctx, _: usize, r: Rec) !void {
    try std.testing.expect(try c.ds.update(r.key, .{ .bits = r.p2 }));
    try std.testing.expectEqual(r.p2, (try c.ds.search(r.key)).?.bits);
}
fn doAbsent(c: *Ctx, _: usize, r: Rec) !void {
    try std.testing.expect((try c.ds.search(r.key)) == null);
    try std.testing.expect(!(try c.ds.update(r.key, .{ .bits = 1 })));
    try std.testing.expect(!(try c.ds.remove(r.key)));
}
fn doRemoveEven(c: *Ctx, i: usize, r: Rec) !void {
    if (i % 2 == 0) try std.testing.expect(try c.ds.remove(r.key));
}
fn doCheckAfterRemove(c: *Ctx, i: usize, r: Rec) !void {
    const v = try c.ds.search(r.key);
    if (i % 2 == 0) try std.testing.expect(v == null) else try std.testing.expectEqual(r.p2, v.?.bits);
}
fn doSecondRemove(c: *Ctx, i: usize, r: Rec) !void {
    try std.testing.expectEqual(i % 2 == 1, try c.ds.remove(r.key));
}
fn doAllGone(c: *Ctx, _: usize, r: Rec) !void {
    try std.testing.expect((try c.ds.search(r.key)) == null);
}

test "random workload (10,000 keys, streamed)" {
    const env = libc.getenv("HAT_TRIE_RANDOM");
    const path: [*:0]const u8 = if (env != null) env else random_default;
    if (libc.fopen(path, "r")) |f| _ = libc.fclose(f) else {
        std.debug.print("zig: random workload skipped (run tests/gen_random.py)\n", .{});
        return;
    }
    for ([_][2]u32{ .{ 512, 16 }, .{ 2048, 16384 } }) |cfg| {
        var ds = try hat.HAT_trie.init(cfg[0], cfg[1]);
        var ctx = Ctx{ .ds = ds };
        try each(path, 'P', &ctx, doInsert);
        try each(path, 'P', &ctx, doSearchAndDup);
        try each(path, 'P', &ctx, doUpdate);
        try each(path, 'A', &ctx, doAbsent);
        try each(path, 'P', &ctx, doRemoveEven);
        try each(path, 'P', &ctx, doCheckAfterRemove);
        try each(path, 'P', &ctx, doSecondRemove);
        try each(path, 'P', &ctx, doAllGone);
        try std.testing.expectEqual(@as(u64, cfg[0]), (try ds.get_stats()).hash_slots);
        _ = ds.destroy();
        std.debug.print("zig: random workload OK ({d} keys, slots {d} limit {d})\n", .{ ctx.count, cfg[0], cfg[1] });
    }
}
