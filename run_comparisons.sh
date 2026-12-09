#! /bin/bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    run_comparisons.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

mapfile -t datasets < <(realpath datasets/*.data)

echo "===== Running benchmarks ====="
echo "===== Running ARTs ====="

for file in "${datasets[@]}"; do
    CORE=4 REPS=2 ./bench_art.sh "$file" "$file"
done

CORE=4 REPS=2 ./bench_art.sh "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"

echo "===== Running HATs ====="
for file in "${datasets[@]}"; do
    CORE=4 REPS=2 ./bench_hat.sh 512 8192 "$file" "$file"
    CORE=4 REPS=2 ./bench_hat.sh 1024 8192 "$file" "$file"
done

CORE=4 REPS=2 ./bench_hat.sh 512 8192 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench_hat.sh 1024 8192 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench_hat.sh 1536 8192 "$(realpath datasets/titles.dat)" "$(realpath datasets/titles.dat)"
CORE=4 REPS=2 ./bench_hat.sh 2048 8192 "$(realpath datasets/hosts.dat)" "$(realpath datasets/hosts.dat)"
CORE=4 REPS=2 ./bench_hat.sh 2048 8192 "$(realpath datasets/hosts_fwd.dat)" "$(realpath datasets/hosts_fwd.dat)"
CORE=4 REPS=2 ./bench_hat.sh 2048 8192 "$(realpath datasets/180m_sha.dat)" "$(realpath datasets/180m_sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 3072 8192 "$(realpath datasets/180m_sha.dat)" "$(realpath datasets/180m_sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 4096 8192 "$(realpath datasets/180m_sha.dat)" "$(realpath datasets/180m_sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 2048 8192 "$(realpath datasets/7m_4096sha.dat)" "$(realpath datasets/7m_4096sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 4096 8192 "$(realpath datasets/7m_4096sha.dat)" "$(realpath datasets/7m_4096sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 4096 2048 "$(realpath datasets/7m_4096sha.dat)" "$(realpath datasets/7m_4096sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 6144 2048 "$(realpath datasets/7m_4096sha.dat)" "$(realpath datasets/7m_4096sha.dat)"
CORE=4 REPS=2 ./bench_hat.sh 8192 8192 "$(realpath datasets/20M_paths.dat)" "$(realpath datasets/20M_paths.dat)"
CORE=4 REPS=2 ./bench_hat.sh 16384 8192 "$(realpath datasets/20M_paths.dat)" "$(realpath datasets/20M_paths.dat)"
CORE=4 REPS=2 ./bench_hat.sh 12288 2048 "$(realpath datasets/32k_paths_large.data)" "$(realpath datasets/32k_paths_large.data)"
CORE=4 REPS=2 ./bench_hat.sh 13312 2048 "$(realpath datasets/32k_paths_large.data)" "$(realpath datasets/32k_paths_large.data)"
CORE=4 REPS=2 ./bench_hat.sh 14336 2048 "$(realpath datasets/32k_paths_large.data)" "$(realpath datasets/32k_paths_large.data)"
CORE=4 REPS=2 ./bench_hat.sh 15360 2048 "$(realpath datasets/32k_paths_large.data)" "$(realpath datasets/32k_paths_large.data)"
CORE=4 REPS=2 ./bench_hat.sh 16384 2048 "$(realpath datasets/32k_paths_large.data)" "$(realpath datasets/32k_paths_large.data)"

echo "===== END ====="
