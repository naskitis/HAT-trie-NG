//
// Project: HAT-trie NG
// Version: 1.0
// File:    build.zig
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

const std = @import("std");

// Zig compiles the C sources straight into your program (no FFI layer, no shared library): the HAT_trie wrapper
// is a thin inline layer over the C functions, so there is no call overhead beyond the C call itself.
//
// In your build.zig:
//     const hat = b.dependency("hat_trie", .{ .target = target, .optimize = optimize });
//     exe.root_module.addImport("hat_trie", hat.module("hat_trie"));
pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const mod = b.addModule("hat_trie", .{
        .root_source_file = b.path("src/hat_trie.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    mod.addIncludePath(b.path("src/c"));

    // Zig 0.17 has no @cImport: the C header is translated by a build step and imported as the module "c".
    const hat_c = b.addTranslateC(.{
        .root_source_file = b.path("src/c/hat_trie_capi.h"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    mod.addImport("c", hat_c.createModule());
    mod.addCSourceFiles(.{
        .root = b.path("src/c"),
        .files = &.{ "hat_trie_capi.c", "hat_trie_ts.c", "nikolas_askitis_hat_trie_ng.c" },
        // Zig's clang enables UBSan in Debug builds by default; the C code is not compiled under it.
        .flags = &.{ "-std=c11", "-fno-sanitize=undefined" },
    });

    const libc_c = b.addTranslateC(.{
        .root_source_file = b.path("src/test_libc.h"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    mod.addImport("libc", libc_c.createModule());

    const tests = b.addTest(.{ .root_module = mod });
    const run_tests = b.addRunArtifact(tests);
    run_tests.setCwd(b.path("."));
    const test_step = b.step("test", "Run tests/vectors.tsv and the random workload");
    test_step.dependOn(&run_tests.step);
}
