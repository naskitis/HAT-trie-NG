#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    threading_mode.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# The thread-safe / single-threaded choice.
#
#   scripts/threading_mode.sh choose   ask (or take THREADING=safe|single) and remember the answer in build/.threading
#   scripts/threading_mode.sh banner   say which kind of bindings was just built
#
# `choose` never asks when THREADING is already set, when YES=1 is set, or when nobody is at the keyboard
# (stdin is not a terminal): it then takes the default, thread-safe.
cd "$(dirname "$0")/.."
mkdir -p build

case "${1:-}" in
choose)
  choice="${THREADING:-}"
  case "$choice" in
    ""|safe|single) ;;
    thread-safe|threadsafe|ts) choice=safe ;;
    single-threaded|singlethreaded|st) choice=single ;;
    *) echo "error: THREADING must be 'safe' or 'single' (got '$choice')" >&2; exit 1 ;;
  esac
  if [ -n "$choice" ]; then
    echo "Build mode: $([ "$choice" = single ] && echo single-threaded || echo thread-safe)  (from THREADING=$choice)"
  elif [ -n "${YES:-}" ] || [ ! -t 0 ]; then
    choice=safe
    echo "Build mode: thread-safe (the default). To build the single-threaded version run: make THREADING=single"
  else
    cat <<'TXT'

================================================================================
 How should the bindings be built?
================================================================================
  [1] Thread-safe   (default)
        A transparent wrapper puts a lock around the HAT-trie NG. Your code looks
        exactly the same, but one HAT_trie can now be shared by many threads
        safely. Locks may add a small cost to each call.

  [2] Single-threaded
        No locks, so it may be a touch faster. Only use it when a HAT_trie is
        never touched by more than one thread at a time: it is NOT safe in a
        concurrent program.

  (The browser / WebAssembly build is always single-threaded: a browser runs
   it on one thread.)
TXT
    while :; do
      echo
      read -r -p "Choose 1 or 2 [1 = thread-safe]: " ans || ans=""
      case "$ans" in
        ""|1|t|T|safe|thread-safe) choice=safe;   break ;;
        2|s|S|single|single-threaded) choice=single; break ;;
        *) echo "Please type 1 or 2 (or just press Enter for thread-safe)." ;;
      esac
    done
    echo
  fi
  echo "$choice" > build/.threading
  ;;
banner)
  mode="$(cat build/.threading 2>/dev/null)"; : "${mode:=safe}"
  echo
  echo "================================================================================"
  if [ "$mode" = single ]; then
    echo " Single-threaded bindings have now been created."
    echo " They have no locks: use each HAT_trie from one thread at a time only."
    echo " (The browser build is single-threaded in either mode.)"
    echo " For the thread-safe version run 'make' again and press Enter, or: make THREADING=safe"
  else
    echo " Thread-safe bindings have now been created."
    echo " One HAT_trie can be shared by many threads; the call syntax is unchanged."
    echo " (The browser build is always single-threaded.)"
    echo " For the lock-free version run 'make' again and choose 2, or: make THREADING=single"
  fi
  echo "================================================================================"
  echo
  ;;
*) echo "usage: $0 choose|banner" >&2; exit 2 ;;
esac
