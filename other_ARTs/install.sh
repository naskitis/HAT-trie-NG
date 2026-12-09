#!/bin/bash

# Project: HAT-trie NG
# Version: 1.0
# File:    Makefile
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# install.sh - fetch the pinned reference ART implementations and build one benchmark program for each:
#   libart_bench   armon/libart                                (C,   BSD-3-Clause)
#   artsync_bench  flode/ARTSynchronized, single-threaded ART  (C++, Apache-2.0)
#   blart_bench    blart 0.6.0 from crates.io                  (Rust, MIT/Apache-2.0)
#   unodb_bench    unodb-dev/unodb, single-threaded unodb::db  (C++20, Apache-2.0)
# Each program uses harness.h, the same loading/timing/memory-reporting code as art_inmem.c.
# Usage: ./install.sh [-y]   (run from this directory; prints a notice and asks to continue when run from a terminal, -y skips the question;
#                               uses sudo only if packages must be installed)
# Tested on Ubuntu 24.04: gcc 13.3, oneTBB 2021.11, rustc 1.85.1 (unodb_bench was tested with gcc 13.3, cmake 4.4.5, Boost 1.92 headers).
set -euo pipefail
cd "$(dirname "$0")"

LIBART_COMMIT=301046804af165269e37da6725f5a4aec9ecc881
ARTSYNC_COMMIT=f00003ec7991da09c3dfc1c84da97c1965106eb3
UNODB_COMMIT=89f52799743ec2093426bdcf7a7cbaaa95ca848c      # master of unodb-dev/unodb, 2026-10-07
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO="sudo"

ASSUME_YES=0
case "${1:-}" in -y|--yes) ASSUME_YES=1 ;; esac
cat << 'NOTICE'
================================================================================================
This script will, on this machine:
  1. install missing system packages with apt (uses sudo): build-essential, git, libtbb-dev, cmake,
     libboost-dev, and rustc-1.85 / cargo-1.85 if no Rust >= 1.85 is installed
  2. download these THIRD-PARTY projects from their upstream sources. They are not part of this
     repository, and each one is governed by its own license:
       libart           https://github.com/armon/libart            BSD-3-Clause
       ARTSynchronized  https://github.com/flode/ARTSynchronized   Apache-2.0
       UnoDB            https://github.com/unodb-dev/unodb        Apache-2.0
       blart 0.6.0      https://crates.io/crates/blart             MIT OR Apache-2.0
                        (its dependencies allocator-api2, paste, zerocopy: MIT / Apache-2.0 /
                         BSD-2-Clause, as each crate declares)
  3. compile benchmark programs that contain their code (libart_bench, artsync_bench, unodb_bench, blart_bench)

Read the LICENSE file inside libart/, ARTSynchronized/ and unodb/ after the download, and the licenses on
crates.io for the Rust crates. The compiled programs include their code, so redistributing them
carries those licenses' conditions. The wrapper sources in this directory are separate code.
================================================================================================
NOTICE
if [ "$ASSUME_YES" != 1 ] && [ -t 0 ]; then
    read -r -p "Continue? [y/N] " ans
    case "$ans" in y|Y|yes|YES) ;; *) echo "Aborted."; exit 1 ;; esac
fi

echo "== 1/6 build dependencies"
missing=()
for p in build-essential git libtbb-dev cmake libboost-dev; do dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p"); done
if [ ${#missing[@]} -gt 0 ]; then
    echo "installing: ${missing[*]}"
    $SUDO apt-get update -qq || true
    $SUDO apt-get install -y "${missing[@]}"
fi

# blart 0.6.0 needs Rust >= 1.85
rust_ok() {
    command -v "$1" >/dev/null 2>&1 && command -v "$2" >/dev/null 2>&1 || return 1
    local v; v=$("$2" --version | awk '{print $2}')
    [ "$(printf '%s\n' 1.85.0 "$v" | sort -V | head -1)" = 1.85.0 ]
}
find_rust() {
    local s
    for s in "" -1.91 -1.89 -1.85; do
        if rust_ok "cargo$s" "rustc$s"; then CARGO="cargo$s"; RUSTC_BIN="rustc$s"; return 0; fi
    done
    return 1
}
CARGO=${RUST_CARGO:-}; RUSTC_BIN=${RUST_RUSTC:-}
if [ -z "$CARGO" ] && ! find_rust; then
    echo "no Rust >= 1.85 found, trying: apt-get install rustc-1.85 cargo-1.85"
    $SUDO apt-get install -y rustc-1.85 cargo-1.85 || true
    find_rust || { echo "ERROR: need Rust >= 1.85 (e.g. via https://rustup.rs). Then rerun with RUST_CARGO=<cargo> RUST_RUSTC=<rustc>."; exit 1; }
fi
echo "using $CARGO / $RUSTC_BIN ($("$RUSTC_BIN" --version))"

echo "== 2/6 fetch the pinned sources"
fetch() {   # fetch <dir> <url> <commit>
    [ -d "$1/.git" ] || git clone -q "$2" "$1"
    if [ "$(git -C "$1" rev-parse HEAD)" != "$3" ]; then git -C "$1" fetch -q origin; git -C "$1" checkout -q "$3"; fi
    echo "$1 at $(git -C "$1" rev-parse --short HEAD)"
}
fetch libart          https://github.com/armon/libart        "$LIBART_COMMIT"
fetch ARTSynchronized https://github.com/flode/ARTSynchronized "$ARTSYNC_COMMIT"
fetch unodb           https://github.com/unodb-dev/unodb         "$UNODB_COMMIT"

echo "== 3/6 libart_bench"
gcc -O3 -march=native -std=gnu11 -w -c libart/src/art.c -o libart_art.o
gcc -O3 -march=native -std=gnu11 -Wall -Wextra -o libart_bench libart_bench.c libart_art.o

echo "== 4/6 artsync_bench"
g++ -O3 -march=native -std=c++14 -w -c ARTSynchronized/ART/Tree.cpp -o artsync_tree.o
g++ -O3 -march=native -std=c++14 -Wall -Wextra -o artsync_bench artsync_bench.cpp artsync_tree.o -ltbb

echo "== 5/6 unodb_bench"
# UnoDB is built with its own CMake project (libunodb.a + libunodb_qsbr.a). Statistics counters are compiled out
# (-DSTATS=OFF) so they cannot skew timings; no tests, benchmarks or git submodules are needed. The wrapper is
# compiled here with the same flags CMake uses for the library (-std=c++20 -DNDEBUG, -mavx2 or -msse4.1).
UNODB_AVX2=OFF; UNODB_ISA=-msse4.1
if grep -qm1 -w avx2 /proc/cpuinfo; then UNODB_AVX2=ON; UNODB_ISA=-mavx2; fi
rm -rf unodb_build
cmake -S unodb -B unodb_build -DCMAKE_BUILD_TYPE=Release -DTESTS=OFF -DBENCHMARKS=OFF -DSTATS=OFF -DAVX2="$UNODB_AVX2" \
    -DCMAKE_CXX_FLAGS="-O3 -march=native" > unodb_build.log 2>&1 || { tail -30 unodb_build.log; exit 1; }
cmake --build unodb_build --target unodb -j"$(nproc)" >> unodb_build.log 2>&1 || { tail -30 unodb_build.log; exit 1; }
g++ -O3 -march=native "$UNODB_ISA" -std=c++20 -DNDEBUG -Wall -Wextra -Iunodb -o unodb_bench unodb_bench.cpp \
    unodb_build/libunodb.a unodb_build/libunodb_qsbr.a -lpthread

echo "== 6/6 blart_bench"
( cd blart_ffi && RUSTC="$RUSTC_BIN" "$CARGO" build --release --locked )
gcc -O3 -march=native -std=gnu11 -Wall -Wextra -o blart_bench blart_bench.c blart_ffi/target/release/libblart_ffi.a \
    -lgcc_s -lutil -lrt -lpthread -lm -ldl -lc

echo "== recording versions in refs_versions.txt (for the write-up)"
{
    echo "# Reference implementations used by the benchmark. Written by setup_refs.sh on $(date -u +%Y-%m-%d)."
    for d in libart ARTSynchronized unodb; do
        echo
        echo "$d"
        echo "  repository : $(git -C "$d" config --get remote.origin.url)"
        echo "  commit     : $(git -C "$d" rev-parse HEAD)"
        echo "  commit date: $(git -C "$d" log -1 --format=%ci)"
        echo "  subject    : $(git -C "$d" log -1 --format=%s)"
        echo "  tag        : $(git -C "$d" describe --tags --exact-match 2>/dev/null || echo 'none at this commit')"
    done
    echo
    echo "blart (Rust crate, built through blart_ffi)"
    echo "  version    : $(grep -A3 'name = "blart"' blart_ffi/Cargo.lock | grep '^version' | cut -d'"' -f2) from crates.io"
    echo "  checksum   : $(grep -A3 'name = "blart"' blart_ffi/Cargo.lock | grep '^checksum' | cut -d'"' -f2)  (sha256 of the .crate file, from Cargo.lock)"
    echo
    echo "build environment"
    echo "  os         : $(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-unknown}"), kernel $(uname -r)"
    echo "  cpu        : $(lscpu 2>/dev/null | awk -F: '/Model name/ {gsub(/^ +/, "", $2); print $2; exit}')"
    echo "  gcc        : $(gcc --version | head -1)"
    echo "  g++        : $(g++ --version | head -1)"
    echo "  rustc      : $("$RUSTC_BIN" --version)"
    echo "  oneTBB     : $(dpkg -s libtbb-dev 2>/dev/null | awk '/^Version:/ {print $2}')"
    echo "  cmake      : $(cmake --version | head -1)"
    echo "  Boost      : $(dpkg -s libboost-dev 2>/dev/null | awk '/^Version:/ {print $2}') (headers only, used by unodb)"
    echo "  unodb ISA  : AVX2=$UNODB_AVX2 (STATS=OFF)"
} > refs_versions.txt
cat refs_versions.txt

echo "== smoke test (5 lines: a, b, a, ab, empty -> 4 unique inserted, 5 found)"
t=$(mktemp); printf 'a\nb\na\nab\n\n' > "$t"
ok=1
for p in libart_bench artsync_bench unodb_bench blart_bench; do
    line=$(./$p "$t" | grep -E '^(libart|ARTsync|unodb|blart):' || true)
    set -- $line
    if [ "${5:-}" = 4 ] && [ "${6:-}" = 5 ]; then echo "  OK    $line"; else echo "  FAIL  $p: '$line'"; ok=0; fi
done
rm -f "$t"
[ "$ok" = 1 ] && echo "All four reference programs are built and working." || { echo "A smoke test failed."; exit 1; }
