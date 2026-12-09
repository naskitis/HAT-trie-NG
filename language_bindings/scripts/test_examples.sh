#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    test_examples.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Runs every example in example-bindings/ whose toolchain is installed; each must exit 0 and print its results.
cd "$(dirname "$0")/.."
ROOT="$PWD"
export HAT_ROOT="$PWD"
. ./scripts/tool_env.sh     # locally installed tools (./.tools): zig, emsdk
fail=0; set -o pipefail
run() { local name=$1 tool=$2 dir=$3; shift 3
  if ! command -v "$tool" >/dev/null; then echo "skip   $name ($tool not installed)"; return; fi
  out=$(cd "example-bindings/$dir" && "$@" 2>&1) || { echo "FAILED $name"; echo "$out"; fail=1; return; }
  grep -q "destroy" <<<"$out" && echo "ok     $name" || { echo "FAILED $name (no output)"; echo "$out"; fail=1; }; }

run python  python3 python  python3 example.py
run node    node    node    bash -c 'npm install --silent && node example.mjs'
run php     php     php     php example.php
run go      go      go      go run .
run rust    cargo   rust    cargo run --quiet
jdk=$(javac -version 2>&1 | sed -n 's/^javac \([0-9]*\).*/\1/p')
if [ -n "$jdk" ] && [ "$jdk" -ge 22 ] && [ -f bindings/java/dist/hat_trie.jar ]; then
  run java javac java java --enable-native-access=ALL-UNNAMED -cp ../../bindings/java/dist/hat_trie.jar Example.java
else echo "skip   java (needs a JDK >= 22 and bindings/java/dist/hat_trie.jar)"; fi
run csharp  dotnet  csharp  dotnet run ${DOTNET_RESTORE_SOURCES:+-p:RestoreSources=$DOTNET_RESTORE_SOURCES}
run elixir  mix     elixir  mix run example.exs
if command -v R >/dev/null && command -v Rscript >/dev/null; then
  mkdir -p build/rlib && R CMD INSTALL --library=build/rlib bindings/r/HAT.trie >/dev/null 2>&1
  run r Rscript r env R_LIBS="$ROOT/build/rlib" Rscript example.R
else echo "skip   r (R not installed)"; fi
if command -v octave >/dev/null && [ -f bindings/matlab/hat_trie_mex.mex ]; then run matlab octave matlab octave --no-gui --quiet hat_trie_example.m
else echo "skip   matlab (needs octave and the staged MEX file)"; fi
if command -v zig >/dev/null; then run zig zig zig zig build run
else echo "skip   zig (not installed; ./scripts/check_toolchains.sh installs it)"; fi
echo "web    (open example-bindings/web/index.html through a local http server; not run here)"
exit $fail
