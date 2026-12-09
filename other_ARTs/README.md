<!--
# Project: HAT-trie NG
# Version: 1.0
# File:    Makefile
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#
-->

# other_ARTs: Installing alternative ART implementations behind the same benchmark harness

This folder lets you run other well-known Adaptive Radix Tree implementations through exactly the same
loading, timing and memory-reporting code (`harness.h`) as the main benchmark, so results are comparable.

**No third-party source code is included in this repository.** `install.sh` downloads it from the
upstream projects when you run it, pinned to exact versions, and builds one benchmark program per project.
Each project has its own license, which applies to the code you download and to the programs you build:

| Program | Upstream | Pinned to | License |
|---|---|---|---|
| `libart_bench` | https://github.com/armon/libart | commit `301046804af165269e37da6725f5a4aec9ecc881` (2021-02-11) | BSD-3-Clause |
| `artsync_bench` | https://github.com/flode/ARTSynchronized | commit `f00003ec7991da09c3dfc1c84da97c1965106eb3` (2026-05-25) | Apache-2.0 |
| `unodb_bench` | https://github.com/unodb-dev/unodb | commit `89f52799743ec2093426bdcf7a7cbaaa95ca848c` (2026-10-07) | Apache-2.0 |
| `blart_bench` | https://crates.io/crates/blart | version 0.6.0, exact versions in `blart_ffi/Cargo.lock` | MIT OR Apache-2.0 |

Please read the `LICENSE` file in each downloaded directory. If you redistribute the built programs, their
licenses' conditions apply (for example, keeping the copyright notice and license text).

## Use
    ./install.sh            # prints a notice, installs build dependencies with apt (sudo), downloads, builds, smoke-tests
    cd ../;                 # the main repo directory should have symbolic links setup that point to the executables in this folder.
    ./bench_arts.sh <dataset to insert> <dataset to search>

`install.sh` writes `refs_versions.txt` (commits, dates, checksums, compiler versions): quote it when
reporting results. The wrapper code in this folder (`harness.h`, `*_bench.*`, `blart_ffi/src/lib.rs`,
`install.sh`) is part of this repository and is covered by its license.
