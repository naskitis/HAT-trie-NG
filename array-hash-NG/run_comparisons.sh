#! /bin/bash

mapfile -t datasets < <(realpath datasets/*.dat)

echo "===== Running benchmarks ====="
echo "===== Running Array Hash ====="

for file in "${datasets[@]}"; do
    CORE=4 REPS=2 ./bench.sh 2097152 "$file" "$file"
    CORE=4 REPS=2 ./bench.sh 4194304 "$file" "$file"
    CORE=4 REPS=2 ./bench.sh 8388608 "$file" "$file"
    CORE=4 REPS=2 ./bench.sh 12582912 "$file" "$file"
    CORE=4 REPS=2 ./bench.sh 16777216 "$file" "$file"
    CORE=4 REPS=2 ./bench.sh 20971520 "$file" "$file"
done
CORE=4 REPS=2 ./bench.sh 2097152 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench.sh 4194304 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench.sh 8388608 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench.sh 12582912 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench.sh 16777216 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
CORE=4 REPS=2 ./bench.sh 20971520 "$(realpath datasets/28772169.dat)" "$(realpath datasets/skew.dat)"
