#
# Project: HAT-trie NG
# Version: 1.0
# File:    hat_config.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Source this from a script that has already cd'd to the project root (". ./scripts/hat_config.sh").
# Gives every script the same three settings the Makefile uses:
#   HAT_BASE_SRC / HAT_BASE_HDR   your HAT-trie NG files (kept in this directory)
#   HAT_NATIVE_FLAGS              "-march=native" (or the platform equivalent) when `make NATIVE=1`, else empty
#   HAT_THREADING                 "safe" (thread-safe, the default) or "single" (no locks), as chosen by `make`
# Prints nothing; POSIX sh compatible.
: "${HAT_BASE_SRC:=nikolas_askitis_hat_trie_ng.c}"
: "${HAT_BASE_HDR:=nikolas_askitis_hat_trie_ng.h}"
if [ -z "${HAT_THREADING:-}" ]; then
  HAT_THREADING="$(cat build/.threading 2>/dev/null)"
fi
: "${HAT_THREADING:=safe}"
export HAT_BASE_SRC HAT_BASE_HDR HAT_THREADING HAT_NATIVE_FLAGS
