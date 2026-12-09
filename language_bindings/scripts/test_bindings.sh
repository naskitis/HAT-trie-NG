#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    test_bindings.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Runs tests/vectors.tsv through every binding whose toolchain is installed.
cd "$(dirname "$0")/.."
export HAT_ROOT="$PWD"
. ./scripts/tool_env.sh     # locally installed tools (./.tools): zig, emsdk
. ./scripts/hat_config.sh    # HAT_THREADING: the multi-threaded tests only apply to the thread-safe build
fail=0
set -o pipefail

# 1. toolchains: report what is missing and offer to install it (see scripts/check_toolchains.sh)
[ -n "$SKIP_CHECK" ] || ./scripts/check_toolchains.sh test
echo

# 2. the random workload every binding streams (10,000 keys, random payloads); needs python3
if command -v python3 >/dev/null; then python3 tests/gen_random.py; else echo "python3 missing: random workload skipped"; fi
echo
run() { local name=$1 tool=$2; shift 2
  if ! command -v "$tool" >/dev/null; then echo "skip   $name ($tool not installed)"; return; fi
  if "$@" 2>&1 | grep -v -e "^Keep the hash slots below" -e "^Keep the max bucket size"; then :; else echo "FAILED $name"; fail=1; fi; }

run python python3 python3 tests/test_python.py
HAT_TRIE_BACKEND=ctypes run python-ctypes python3 python3 tests/test_python.py
if [ "$HAT_THREADING" = single ]; then echo "skip   python-threads (single-threaded build: no locks, so no shared-handle test)"
else
  run python-threads python3 python3 tests/test_threads.py
  HAT_TRIE_BACKEND=ctypes run python-threads-ctypes python3 python3 tests/test_threads.py
fi
run node   node    bash -c 'cd bindings/node && { [ -d node_modules ] || npm install --silent; } && cd ../.. && node tests/test_node.mjs'
HAT_TRIE_BACKEND=koffi run node-koffi node bash -c 'cd bindings/node && { [ -d node_modules/koffi ] || npm install --silent; } && cd ../.. && node tests/test_node.mjs'
run php    php     php tests/test_php.php
[ -f bindings/php/native/hat_trie_ext.so ] && run php-ext php php -d extension=bindings/php/native/hat_trie_ext.so tests/test_php.php
run go     go      bash -c 'cd bindings/go && out=$(go test -v ./... 2>&1) && grep -o "go: .*OK.*" <<<"$out" || { echo "$out"; false; }'
run rust   cargo   bash -c 'cd bindings/rust && out=$(cargo test --quiet -- --nocapture 2>&1) && grep "OK" <<<"$out" || { echo "$out"; false; }'
jdk=$(javac -version 2>&1 | sed -n 's/^javac \([0-9]*\).*/\1/p')
if [ -n "$jdk" ] && [ "$jdk" -ge 22 ]; then
  run java javac bash -c 'cd bindings/java && out=$(mktemp -d) && javac --release 22 -d "$out" $(find src -name "*.java") && java --enable-native-access=ALL-UNNAMED -cp "$out:src/main/resources" hat_trie.VectorsTest ../../tests/vectors.tsv 2>&1 | grep -v JAVA_TOOL_OPTIONS; rc=${PIPESTATUS[0]}; rm -rf "$out"; exit $rc'
else echo "skip   java (needs a JDK >= 22 for java.lang.foreign)"; fi
run csharp dotnet bash -c 'cd bindings/csharp/tests/VectorsTest && dotnet run -c Release ${DOTNET_RESTORE_SOURCES:+-p:RestoreSources=$DOTNET_RESTORE_SOURCES} -- ../../../../tests/vectors.tsv'
run elixir mix bash -c 'cd bindings/elixir && MIX_ENV=test mix test 2>&1 | grep -E "OK|failure|error|\\*\\*" ; [ ${PIPESTATUS[0]} -eq 0 ]'
# R: install the source package into a scratch library, then run the tests against it
if command -v R >/dev/null && command -v Rscript >/dev/null; then
  mkdir -p build/rlib
  if R CMD INSTALL --library=build/rlib bindings/r/HAT.trie >build/rlib/install.log 2>&1; then
    R_LIBS=build/rlib run r Rscript Rscript tests/test_r.R
  else echo "FAILED r (R CMD INSTALL; see build/rlib/install.log)"; fail=1; fi
else echo "skip   r (R not installed)"; fi

# MATLAB / Octave: needs the compiled MEX file (make bindings builds it with Octave's mkoctfile)
if command -v matlab >/dev/null && ls bindings/matlab/hat_trie_mex.mex* >/dev/null 2>&1; then
  run matlab matlab matlab -batch "run('tests/test_matlab.m')"
elif command -v octave >/dev/null && [ -f bindings/matlab/hat_trie_mex.mex ]; then
  run octave octave octave --no-gui --quiet tests/test_matlab.m
else echo "skip   matlab/octave (no MEX build: install octave + octave-dev, or run bindings/matlab/build.m in MATLAB)"; fi

# Zig (on PATH, or installed into ./.tools by check_toolchains.sh)
if command -v zig >/dev/null; then
  run zig bash bash -c "cd bindings/zig && zig build test 2>&1 | grep -E '^zig:|error:'; exit \${PIPESTATUS[0]}"
else echo "skip   zig (not installed; ./scripts/check_toolchains.sh installs it)"; fi

[ -f bindings/web/hat_trie_wasm.js ] && run web node node tests/test_web.mjs || echo "skip   web (run 'make wasm' first)"
exit $fail
