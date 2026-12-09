//
// Project: HAT-trie NG
// Version: 1.0
// File:    build.rs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

fn main() {
    // `make THREADING=single` writes HAT_CAPI_SINGLE_THREADED into csrc/hat_trie_config.h. That build has no locks in the
    // C layer, so the Rust type must not be Sync there (see src/lib.rs).
    println!("cargo:rustc-check-cfg=cfg(hat_single_threaded)");
    let cfg = std::fs::read_to_string("csrc/hat_trie_config.h").unwrap_or_default();
    if cfg.lines().any(|l| l.trim_start().starts_with("#define HAT_CAPI_SINGLE_THREADED")) {
        println!("cargo:rustc-cfg=hat_single_threaded");
    }
    cc::Build::new()
        .include("csrc")
        .file("csrc/hat_trie_capi.c")
        .file("csrc/hat_trie_ts.c")
        .file("csrc/nikolas_askitis_hat_trie_ng.c")
        .flag_if_supported("-std=c11")
        .flag_if_supported("-pthread")
        .define("_GNU_SOURCE", None)
        .warnings(false)
        .compile("hat_trie_c");
    println!("cargo:rerun-if-changed=csrc");
}
