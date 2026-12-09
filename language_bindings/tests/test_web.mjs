//
// Project: HAT-trie NG
// Version: 1.0
// File:    test_web.mjs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// Run after `make wasm` (needs the Emscripten-built bindings/web/hat_trie_wasm.js).
import { HAT_trie } from '../bindings/web/hat_trie.js';
import { run } from './web_suite.mjs';
await run(HAT_trie);
