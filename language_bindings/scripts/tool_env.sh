#
# Project: HAT-trie NG
# Version: 1.0
# File:    tool_env.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Source this (". ./scripts/tool_env.sh" from the project root): puts the tools that check_toolchains.sh installed
# locally into ./.tools (the zig wrapper, the Emscripten SDK) first on PATH. Prints nothing; POSIX sh compatible.
_root="${HAT_ROOT:-$PWD}"
[ -d "$_root/.tools/bin" ] && PATH="$_root/.tools/bin:$PATH"
if [ -f "$_root/.tools/emsdk/emsdk_env.sh" ]; then
  EMSDK_QUIET=1
  export EMSDK_QUIET
  . "$_root/.tools/emsdk/emsdk_env.sh" >/dev/null 2>&1
fi
export PATH
unset _root
