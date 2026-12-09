#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    run_benchmarks.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Per-call cost of every binding against a direct C call: 10,000 random keys inserted, then searched 100 times
# (1,000,000 calls). Run `make bindings` first. The difference to the C line is the binding's overhead.
#
#   CORE=4 make bench     pin every benchmark (and the builds this script triggers) to CPU core 4 with taskset,
#                         e.g. a core you isolated for benchmarking. A list or range also works: CORE=4,5 or CORE=2-3.
#                         Without CORE nothing is pinned.
cd "$(dirname "$0")/.."
export HAT_ROOT="$PWD"
. ./scripts/tool_env.sh
. ./scripts/hat_config.sh      # HAT_BASE_SRC, HAT_THREADING

# Pin by re-running this script under taskset; every process it starts inherits the affinity (JVM, .NET, cargo, ...).
if [ -n "${CORE:-}" ] && [ -z "${HAT_BENCH_PINNED:-}" ]; then
  if ! [[ "$CORE" =~ ^[0-9]+([,-][0-9]+)*$ ]]; then
    echo "error: CORE must be a CPU number such as CORE=4 (or a list/range: CORE=4,5 or CORE=2-3), not '$CORE'" >&2; exit 1
  fi
  if ! command -v taskset >/dev/null 2>&1; then
    echo "warning: CORE=$CORE was given but taskset is not installed (Linux: part of util-linux), so nothing is pinned." >&2
  elif ! taskset -c "$CORE" true 2>/dev/null; then
    echo "error: cannot run on CPU core '$CORE' here (this machine has cores 0-$(( $(nproc --all) - 1 )))" >&2; exit 1
  else
    echo "Benchmarks pinned to CPU core $CORE (taskset -c $CORE)"
    HAT_BENCH_PINNED=1 exec taskset -c "$CORE" "$0" "$@"
  fi
fi
echo "Benchmarking the $([ "$HAT_THREADING" = single ] && echo single-threaded || echo thread-safe) bindings${CORE:+ on core $CORE}"
echo "(each figure is the best of 5 rounds, after a warm-up pass; the same C code is behind every line)"
mkdir -p build

# The C baseline below is compiled with fixed flags, while the Rust and Go builds compile the same C sources through their
# own toolchains, which also read these variables. A value set in your shell can therefore make their machine code differ
# from the baseline, and a binding then looks "faster than C". (CFLAGS is not listed: `make` sets its own.)
amb=""
for v in CGO_CFLAGS CGO_CPPFLAGS RUSTFLAGS CARGO_ENCODED_RUSTFLAGS; do
  [ -n "${!v:-}" ] && amb="$amb  $v=${!v}"
done
if [ -n "$amb" ]; then
  echo "note: set in your environment, and picked up by some of the builds below but not by the C baseline:$amb"
  echo "      For a like-for-like comparison run with them unset, e.g.  env -u RUSTFLAGS -u CGO_CFLAGS make bench"
fi
[ -f tests/data/random.tsv ] || python3 tests/gen_random.py
DATA="$PWD/tests/data/random.tsv"
have() { command -v "$1" >/dev/null 2>&1; }

cc -O3 -std=c11 -pthread ${HAT_NATIVE_FLAGS:-} -Icapi -I. benchmarks/bench_c.c capi/hat_trie_capi.c capi/hat_trie_ts.c "$HAT_BASE_SRC" -o build/bench_c && build/bench_c "$DATA"
have rustc && have cargo && ( mkdir -p bindings/rust/examples && cp benchmarks/rust_bench.rs bindings/rust/examples/bench.rs && cd bindings/rust \
  && cargo run --release --quiet --example bench -- "$DATA" 2>&1 | tail -1; rm -rf examples )
have dotnet && ( cd benchmarks/csharp_bench && dotnet run -c Release ${DOTNET_RESTORE_SOURCES:+-p:RestoreSources=$DOTNET_RESTORE_SOURCES} -- "$DATA" 2>&1 | tail -1 )
jdk=$(javac -version 2>&1 | sed -n 's/^javac \([0-9]*\).*/\1/p')
if [ -n "$jdk" ] && [ "$jdk" -ge 22 ] && [ -f bindings/java/dist/hat_trie.jar ]; then
  out=$(mktemp -d); javac --release 22 -cp bindings/java/dist/hat_trie.jar -d "$out" benchmarks/java/Bench.java 2>&1 | grep -v JAVA_TOOL
  java --enable-native-access=ALL-UNNAMED -cp "bindings/java/dist/hat_trie.jar:$out" Bench "$DATA" 2>&1 | grep -v JAVA_TOOL; rm -rf "$out"; fi
have python3 && python3 benchmarks/bench_python.py "$DATA"
have python3 && HAT_TRIE_BACKEND=ctypes python3 benchmarks/bench_python.py "$DATA"
have php && [ -f bindings/php/native/hat_trie_ext.so ] && php -d extension=bindings/php/native/hat_trie_ext.so benchmarks/bench_php.php "$DATA"
have php && php benchmarks/bench_php.php "$DATA"
have node && node benchmarks/bench_node.mjs "$DATA"
have node && [ -d bindings/node/node_modules/koffi ] && HAT_TRIE_BACKEND=koffi node benchmarks/bench_node.mjs "$DATA"
have go && ( cd bindings/go && cp ../../benchmarks/go_bench_test.go . && go test -run TestBenchmark -v . 2>&1 | grep -E "^go "; rm -f go_bench_test.go )
have mix && ( cd bindings/elixir && MIX_ENV=test mix run ../../benchmarks/bench_elixir.exs 2>&1 | tail -1 )
have Rscript && [ -d build/rlib/HAT.trie ] && R_LIBS=build/rlib Rscript benchmarks/bench_r.R
exit 0
