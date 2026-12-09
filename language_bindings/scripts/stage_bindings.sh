#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    stage_bindings.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Copies the built library / C sources into each binding package so that every
# package directory is self-contained (copy it anywhere and import it).
set -euo pipefail
cd "$(dirname "$0")/.."
. ./scripts/hat_config.sh      # HAT_BASE_SRC / HAT_BASE_HDR / HAT_THREADING

PY=bindings/python/hat_trie
NODE=bindings/node/native
PHP=bindings/php/native
GO=bindings/go
RUST=bindings/rust/csrc
EX=bindings/elixir/c_src
JAVA=bindings/java/src/main/resources/native
CS=bindings/csharp/runtimes

# A zip does not keep empty directories, so make sure every directory this script copies into exists.
mkdir -p "$PY" "$NODE" "$PHP" "$GO" "$RUST" "$EX" bindings/r/HAT.trie/src bindings/matlab/src bindings/zig/src/c

if [[ "${1:-}" == "--clean" ]]; then
  rm -f "$PY"/libhat_trie.* "$PY"/_ext*.so "$NODE"/libhat_trie.* "$NODE"/hat_trie.node "$PHP"/libhat_trie.* "$PHP"/hat_trie_ext.so
  rm -f "$GO"/*.c "$GO"/*.h
  rm -rf "$RUST"
  rm -f bindings/zig/src/c/*.c bindings/zig/src/c/*.h; rm -rf bindings/zig/.zig-cache bindings/zig/zig-out
  rm -rf bindings/matlab/src/*.c bindings/matlab/src/*.h bindings/matlab/*.mex bindings/matlab/*.mexa64 bindings/matlab/*.o
  rm -f bindings/r/HAT.trie/src/*.c bindings/r/HAT.trie/src/*.h bindings/r/HAT.trie/src/*.o bindings/r/HAT.trie/src/*.so
  rm -f bindings/web/hat_trie_wasm.js example-bindings/python/hat_trie example-bindings/php/hat_trie example-bindings/web/hat_trie.js example-bindings/web/hat_trie_wasm.js
  rm -rf example-bindings/zig/.zig-cache example-bindings/zig/zig-out benchmarks/csharp_bench/bin benchmarks/csharp_bench/obj example-bindings/node/node_modules example-bindings/node/package-lock.json example-bindings/go/go.sum example-bindings/rust/target example-bindings/rust/Cargo.lock example-bindings/csharp/bin example-bindings/csharp/obj example-bindings/elixir/_build example-bindings/elixir/mix.lock
  rm -f "$EX"/hat_trie_capi.* "$EX"/hat_trie_ts.* "$EX"/hat_trie_options.h "$EX"/hat_trie_config.h "$EX"/nikolas_askitis_hat_trie* && rm -rf bindings/elixir/priv bindings/elixir/_build
  rm -rf "$JAVA" "$CS" bindings/java/dist bindings/csharp/bin bindings/csharp/obj bindings/csharp/tests/VectorsTest/bin bindings/csharp/tests/VectorsTest/obj
  echo "staged artifacts removed"; exit 0
fi

LIB="$1"; shift
SRC=("$@")
# `make` writes this file; if the script is run by hand, write it for the current mode
[ -f capi/hat_trie_config.h ] || ./scripts/write_config.sh capi/hat_trie_config.h "$HAT_THREADING" "$HAT_BASE_HDR"

# Prebuilt-library packages: Python, Node, PHP
mkdir -p "$NODE" "$PHP"
cp "$LIB" "$PY/"; cp "$LIB" "$NODE/"; cp "$LIB" "$PHP/"

# Python: native extension (compiled with the C sources, so it needs no libhat_trie.so); skipped without python3-dev
if command -v python3-config >/dev/null && [[ -f "$(python3 -c 'import sysconfig;print(sysconfig.get_paths()["include"])')/Python.h" ]]; then
  EXT_SUFFIX="$(python3 -c 'import sysconfig;print(sysconfig.get_config_var("EXT_SUFFIX"))')"
  cc -O3 -std=gnu11 -pthread -fPIC -shared -fvisibility=hidden ${HAT_NATIVE_FLAGS:-} $(python3-config --includes) -Icapi -I. \
     capi/ext/hat_trie_python.c capi/hat_trie_capi.c capi/hat_trie_ts.c "$HAT_BASE_SRC" \
     -o "$PY/_ext$EXT_SUFFIX" && echo "built Python extension _ext$EXT_SUFFIX" \
     || echo "Python extension build failed; hat_trie falls back to ctypes"
else
  echo "python3-dev not found: skipping the Python extension (hat_trie falls back to ctypes)"
fi

# Node: Node-API addon (plain C, compiled with the C sources); skipped when the Node headers are missing
if command -v node >/dev/null; then
  NODE_INC="$(node -p "require('path').resolve(process.execPath, '../../include/node')")"
  [[ -f "$NODE_INC/node_api.h" ]] || NODE_INC=/usr/include/node
  if [[ -f "$NODE_INC/node_api.h" ]]; then
    case "$(uname -s)" in Darwin) NODE_LD="-undefined dynamic_lookup" ;; *) NODE_LD="" ;; esac
    cc -O3 -std=gnu11 -pthread -fPIC -shared -fvisibility=hidden ${HAT_NATIVE_FLAGS:-} $NODE_LD -I"$NODE_INC" -Icapi -I. \
       capi/ext/hat_trie_node.c capi/hat_trie_capi.c capi/hat_trie_ts.c "$HAT_BASE_SRC" -o "$NODE/hat_trie.node" \
       && echo "built Node addon hat_trie.node" || echo "Node addon build failed; hat_trie falls back to koffi"
  else echo "Node headers not found: skipping the Node addon (hat_trie falls back to koffi)"; fi
fi

# PHP: native extension (optional; the FFI class in bindings/php/src is the zero-setup fallback)
if command -v phpize >/dev/null && command -v php-config >/dev/null; then
  PB="$(mktemp -d)"
  cp capi/ext/hat_trie_php.c capi/ext/config.m4 capi/hat_trie_capi.[ch] capi/hat_trie_ts.[ch] capi/hat_trie_options.h capi/hat_trie_config.h "$HAT_BASE_SRC" "$HAT_BASE_HDR" "$PB/"
  ( cd "$PB" && phpize >/dev/null 2>&1 && ./configure --enable-hat_trie >/dev/null 2>&1 && make -j"$(nproc 2>/dev/null || echo 2)" >/dev/null 2>&1 ) \
    && cp "$PB/modules/hat_trie.so" "$PHP/hat_trie_ext.so" && echo "built PHP extension bindings/php/native/hat_trie_ext.so" \
    || echo "PHP extension build failed; the FFI class is used instead"
  rm -rf "$PB"
else
  echo "phpize not found (php-dev): skipping the PHP extension (the FFI class is used instead)"
fi

# R: a source package; R CMD INSTALL compiles these (native .Call code + the C sources)
cp capi/ext/hat_trie_r.c "${SRC[@]}" bindings/r/HAT.trie/src/

# MATLAB / Octave: C sources for build.m, and a prebuilt MEX file when Octave's mkoctfile is available
cp capi/ext/hat_trie_mex.c "${SRC[@]}" bindings/matlab/src/
if command -v mkoctfile >/dev/null; then
  mkoctfile --mex -Ibindings/matlab/src -o bindings/matlab/hat_trie_mex bindings/matlab/src/hat_trie_mex.c bindings/matlab/src/hat_trie_capi.c bindings/matlab/src/hat_trie_ts.c "bindings/matlab/src/$HAT_BASE_SRC" >/dev/null 2>&1 \
    && rm -f hat_trie_mex.o hat_trie_capi.o hat_trie_ts.o "${HAT_BASE_SRC%.c}.o" bindings/matlab/*.o && echo "built Octave MEX bindings/matlab/hat_trie_mex.mex" \
    || echo "Octave MEX build failed"
fi

# Zig: the C sources are compiled into the Zig program by build.zig
mkdir -p bindings/zig/src/c; cp "${SRC[@]}" bindings/zig/src/c/

# Source-built packages: Go (cgo compiles *.c in the package dir), Rust (build.rs + cc crate)
cp "${SRC[@]}" "$GO/"
mkdir -p "$RUST"; cp "${SRC[@]}" "$RUST/"
# Elixir: the NIF is compiled from these (the Mix project's own compile step runs `make`)
cp "${SRC[@]}" "$EX/"

# Java (resources inside the jar) and C# (NuGet runtimes/<rid>/native layout)
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64)  JD=linux-x86_64;  CD=linux-x64 ;;
  Linux-aarch64) JD=linux-aarch64; CD=linux-arm64 ;;
  Darwin-arm64)  JD=macos-aarch64; CD=osx-arm64 ;;
  Darwin-x86_64) JD=macos-x86_64;  CD=osx-x64 ;;
  *) JD=; CD= ;;
esac
if [[ -n "$JD" ]]; then
  mkdir -p "$JAVA/$JD" "$CS/$CD/native"
  cp "$LIB" "$JAVA/$JD/"; cp "$LIB" "$CS/$CD/native/"
fi

# Java: build dist/hat_trie.jar (classes + bundled native library) when a JDK >= 22 is available
if command -v javac >/dev/null && [[ "$(javac -version 2>&1 | sed -n 's/^javac \([0-9]*\).*/\1/p')" -ge 22 ]]; then
  out=$(mktemp -d)
  javac --release 22 -d "$out" $(find bindings/java/src/main -name '*.java') \
    && mkdir -p bindings/java/dist \
    && jar --create --file bindings/java/dist/hat_trie.jar -C "$out" . -C bindings/java/src/main/resources . \
    && echo "built bindings/java/dist/hat_trie.jar"
  rm -rf "$out"
fi

./scripts/link_examples.sh
echo "staged $(basename "$LIB") -> python, node, php, java, csharp; C sources -> go, rust, elixir, zig, r, matlab ($([ "$HAT_THREADING" = single ] && echo single-threaded || echo thread-safe) build)"
