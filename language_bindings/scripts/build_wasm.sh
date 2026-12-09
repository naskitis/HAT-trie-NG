#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    build_wasm.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Always single-threaded (-DHAT_CAPI_SINGLE_THREADED below), whichever mode `make` was asked for: a browser runs it on one thread.
# Builds the browser module bindings/web/hat_trie_wasm.js with Emscripten (used by `make wasm` / `make bindings`).
#   WASM_MEM=lowered (default)  64-bit pointers lowered to wasm32 (-sMEMORY64=2): also runs in Safari/iOS.
#   WASM_MEM=native             true wasm64 (-m64): Chrome/Edge 133+ and Firefox 134+, not Safari.
# If Emscripten rejects the lowered mode (it is deprecated and may be removed), this retries as true wasm64.
cd "$(dirname "$0")/.."
export HAT_ROOT="$PWD"
. ./scripts/tool_env.sh
. ./scripts/hat_config.sh      # HAT_BASE_SRC

if ! command -v emcc >/dev/null; then
  echo "emcc not found. Run ./scripts/check_toolchains.sh wasm: it installs the official Emscripten SDK into ./.tools"; exit 1
fi
OUT=bindings/web/hat_trie_wasm.js
EXPORTS=_hatw_abi_version,_hatw_stats_size,_hatw_malloc,_hatw_free,_hatw_new,_hatw_destroy,_hatw_insert,_hatw_update,_hatw_remove,_hatw_search,_hatw_get_stats,_hatw_version
mkdir -p bindings/web

build() {
  emcc -O3 -std=c11 -Wno-c23-extensions -DHAT_CAPI_SINGLE_THREADED -I. -Icapi capi/hat_trie_wasm.c capi/hat_trie_capi.c "$HAT_BASE_SRC" \
    "$@" -sALLOW_MEMORY_GROWTH=1 -sMODULARIZE=1 -sEXPORT_ES6=1 -sSINGLE_FILE=1 \
    -sENVIRONMENT=web,worker,node --no-entry -sEXPORTED_FUNCTIONS=$EXPORTS -sEXPORTED_RUNTIME_METHODS=HEAPU8 -o "$OUT"
}
fail() {
  echo
  echo "The browser build failed. If the error above mentions FROZEN_CACHE, this emcc comes from a distro package whose"
  echo "libraries are 32-bit only, but this library needs 64-bit pointers. Run ./scripts/check_toolchains.sh wasm to install"
  echo "the official Emscripten SDK into ./.tools (it is picked up automatically). Every other binding is unaffected."
  exit 1
}

if [ "${WASM_MEM:-lowered}" = native ]; then
  build -m64 || fail
else
  out="$(build -sMEMORY64=2 2>&1)" && rc=0 || rc=$?
  echo "$out"
  if [ "$rc" -ne 0 ]; then
    grep -q FROZEN_CACHE <<<"$out" && fail          # a 32-bit-only distro package: retrying cannot help
    echo
    echo "-sMEMORY64=2 failed (newer Emscripten releases may have removed it); retrying as true wasm64 (-m64)."
    echo "That build runs in Chrome/Edge 133+ and Firefox 134+ but not in Safari."
    build -m64 || fail
  fi
fi
echo "built $OUT"
