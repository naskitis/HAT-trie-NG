#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    link_examples.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Links the staged bindings into example-bindings/ so every example runs in place, as if the files had been
# copied into the developer's project. Called by `make bindings` and `make wasm`.
cd "$(dirname "$0")/.."
ln -sfn ../../bindings/python/hat_trie example-bindings/python/hat_trie
ln -sfn ../../bindings/php          example-bindings/php/hat_trie
ln -sfn ../../bindings/web/hat_trie.js example-bindings/web/hat_trie.js
[ -f bindings/web/hat_trie_wasm.js ] && ln -sfn ../../bindings/web/hat_trie_wasm.js example-bindings/web/hat_trie_wasm.js
exit 0
