#!/bin/bash

#
# Project: HAT-trie NG
# Version: 1.0
# File:    bench.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Usage:
#   ./bench.sh <insert_file> <search_file>                       (slots=512, bucket_limit=8192)
#   ./bench.sh <slots> <bucket_limit> <insert_file> <search_file>
# Run it as a normal user: it re-runs itself through sudo and prints the exact command first, e.g.
#   + sudo THP_MODE=madvise MALLOC_THP=1 REPS=1 ./bench.sh 512 8192 dataset1 dataset2
#
# TO ADD OR REMOVE A DATA STRUCTURE: edit the PROGRAMS list below. Nothing else needs to change.
#
# stdout = one summary line per run (grouped by program, in PROGRAMS order), then a dashed block with one aligned average line per program.
# Progress and notes go to stderr.  Show only the averages with:  ./bench.sh ... 2>/dev/null | sed -n '/^-----/,$p'
# The full output of every run is kept in raw_benchmark_results/result_<label>_r<rep>.txt
# If a program crashes (non-zero exit, killed by a signal, or no summary line) the error and reason are printed, the script moves on to the next run,
# and that program is left out of the averages; a NOTE under the averages says which program crashed and why (stderr of each run: result_<label>_r<rep>.err).
#
# Environment options (defaults shown; override on the command line, e.g.  REPS=3 THP_MODE=never ./bench.sh a b):
#   REPS=1            repetitions per program (use a multiple of the number of programs so each runs in every position)
#   CORE=<n>          pin to this logical CPU instead of auto-picking (e.g. CORE=4 for an isolcpus core)
#   THP_MODE=madvise  transparent huge pages during the runs: never | madvise | always
#   MALLOC_THP=1      give malloc-based programs huge pages via glibc (needs THP_MODE=madvise or always)
#   DEFAULT_SLOTS=512  DEFAULT_BUCKET=8192   used when only the two dataset files are given
#   MEM_LIMIT_GIB=0   address-space cap (ulimit -v, in GiB) for the programs listed in MEM_LIMITED below (default: unodb only); 0 = no cap at all.
#                     A capped program that tries to use more dies at once with std::bad_alloc / a failed allocation (reported as a crash,
#                     see above) instead of pushing the machine into swap. Programs not in MEM_LIMITED are never capped.
#                     Keep it above the largest VmPeak the capped program should reach if it is meant to finish, and below RAM.
#                     e.g.  MEM_LIMIT_GIB=50 ./bench_art.sh insert.txt search.txt

# =====================================================================================
# PROGRAMS TO COMPARE:  'label|command'
# Placeholders: {slots} {bucket} {insert} {search}  (the four command-line arguments)
# The label must have no spaces. Each program must print a summary line of the form
#   <name>: <n1> <n2> <n3> <n4> <n5>
# =====================================================================================
PROGRAMS=(
    'ART(malloc)|./art_inmem_malloc {insert} {search}'
    'ART(arena)|./art_inmem_arena {insert} {search}'
    'libart|./libart_bench {insert} {search}'
    'ARTsync|./artsync_bench {insert} {search}'
    'blart|./blart_bench {insert} {search}'
#     'unodb|./unodb_bench {insert} {search}'
)
# =====================================================================================
# PROGRAMS THE MEMORY CAP APPLIES TO (labels from the list above). Only used when MEM_LIMIT_GIB > 0.
# =====================================================================================
MEM_LIMITED=( 'unodb' )
# =====================================================================================

#set -u
#set -o pipefail

case $# in
    2) set -- "${DEFAULT_SLOTS:-512}" "${DEFAULT_BUCKET:-8192}" "$1" "$2" ;;
    4) ;;
    *) echo "usage: $0 [<slots> <bucket_limit>] <insert_file> <search_file>" >&2; exit 2 ;;
esac
SLOTS=$1; BUCKET=$2; INSERT=$3; SEARCH=$4

export THP_MODE=${THP_MODE:-madvise}
export MALLOC_THP=${MALLOC_THP:-1}
export REPS=${REPS:-1}
export MEM_LIMIT_GIB=${MEM_LIMIT_GIB:-0}
case $MEM_LIMIT_GIB in ''|*[!0-9]*) echo "MEM_LIMIT_GIB must be a whole number of GiB (0 = no cap), got: $MEM_LIMIT_GIB" >&2; exit 2 ;; esac
CORE=${CORE:-}                               # empty = auto-pick; set e.g. CORE=4 to force a core

envs=(THP_MODE="$THP_MODE" MALLOC_THP="$MALLOC_THP" REPS="$REPS" MEM_LIMIT_GIB="$MEM_LIMIT_GIB")
[ -n "$CORE" ] && envs+=(CORE="$CORE")       # sudo resets the environment, so pass it explicitly

if [ "$(id -u)" -ne 0 ]; then                # not root: re-run this script through sudo
    cmd=(sudo "${envs[@]}" "$0" "$@")
    exec "${cmd[@]}"
fi
{
    printf '+ '; [ -n "${SUDO_USER:-}" ] && printf 'sudo '
    printf '%q ' "${envs[@]}" "$0" "$@"; echo
} >&2

OUTDIR=raw_benchmark_results
N=${#PROGRAMS[@]}
[ "$N" -gt 0 ] || { echo "PROGRAMS is empty" >&2; exit 2; }

LABELS=()
for entry in "${PROGRAMS[@]}"; do
    label=${entry%%|*}
    [[ $label != *[[:space:]]* && $entry == *"|"* ]] || { echo "bad PROGRAMS entry (need 'label|command', no spaces in label): $entry" >&2; exit 2; }
    LABELS+=("$label")
done

for ml in "${MEM_LIMITED[@]}"; do
    [[ " ${LABELS[*]} " == *" $ml "* ]] || echo "WARNING: MEM_LIMITED lists '$ml', which is not in PROGRAMS (cap not applied to it)" >&2
done

mkdir -p "$OUTDIR"
[ -n "${SUDO_USER:-}" ] && chown "$SUDO_USER": "$OUTDIR" 2>/dev/null

expand_list() {           # "0-3,8,10-11" -> "0 1 2 3 8 10 11"
    local part out=""
    for part in ${1//,/ }; do
        if [[ $part == *-* ]]; then out+=" $(seq "${part%-*}" "${part#*-}")"; else out+=" $part"; fi
    done
    echo $out
}

# stdin: one line per usable cpu: "<cpu> <busy%> <max_freq_khz> <thread_siblings_list>"
# stdout: "<cpu> <core load%>" for the best physical core
choose_core() {
    local -A busy=() sibs=() freq=()
    local cpu b f sl first load s
    while read -r cpu b f sl; do
        busy[$cpu]=$b; freq[$cpu]=$f; sibs[$cpu]=$(expand_list "$sl")
    done
    for cpu in "${!busy[@]}"; do
        set -- ${sibs[$cpu]}; first=$1
        [ "$cpu" = "$first" ] || continue                  # only the first hardware thread of each physical core
        load=0                                             # core load = its busiest hardware thread
        for s in ${sibs[$cpu]}; do [ "${busy[$s]:-0}" -gt "$load" ] && load=${busy[$s]}; done
        echo "$(( load / 5 )) ${freq[$cpu]} $load $cpu"
    done | sort -k1,1n -k2,2nr -k3,3n -k4,4nr | head -1 | { read -r _ _ load cpu; echo "${cpu:--1} ${load:-0}"; }
}

# Prints the logical CPUs that are performance cores ("0 1 2 ..."), and how it decided on stderr.
#   1. Intel hybrid: /sys/devices/cpu_core/cpus lists the P-cores (E-cores are in cpu_atom).
#   2. cpu_capacity (Arm-style heterogeneous systems): keep CPUs with >= 85% of the highest capacity.
#   3. cpuinfo_max_freq: keep CPUs with >= 85% of the highest max frequency (E-cores are well below that).
# If nothing distinguishes the CPUs (homogeneous machine) every CPU counts as a performance core.
detect_perf_cpus() {
    local d cpu v best bestcap=0 bestf=0 method out=""
    local -A cap=() frq=() val=()
    if [ -s /sys/devices/cpu_core/cpus ]; then
        echo "pick_core: performance cores: $(cat /sys/devices/cpu_core/cpus) (from /sys/devices/cpu_core/cpus)" >&2
        expand_list "$(cat /sys/devices/cpu_core/cpus)"
        return
    fi
    for d in /sys/devices/system/cpu/cpu[0-9]*; do
        cpu=${d##*/cpu}
        cap[$cpu]=$(cat "$d/cpu_capacity" 2>/dev/null || echo 0)
        frq[$cpu]=$(cat "$d/cpufreq/cpuinfo_max_freq" 2>/dev/null || echo 0)
        [ "${cap[$cpu]}" -gt "$bestcap" ] && bestcap=${cap[$cpu]}
        [ "${frq[$cpu]}" -gt "$bestf" ]   && bestf=${frq[$cpu]}
    done
    if [ "$bestcap" -gt 0 ]; then
        method=cpu_capacity; best=$bestcap; for cpu in "${!cap[@]}"; do val[$cpu]=${cap[$cpu]}; done
    elif [ "$bestf" -gt 0 ]; then
        method=cpuinfo_max_freq; best=$bestf; for cpu in "${!frq[@]}"; do val[$cpu]=${frq[$cpu]}; done
    else
        method="no heterogeneity info, all CPUs"; best=1; for cpu in "${!cap[@]}"; do val[$cpu]=1; done
    fi
    for cpu in $(printf '%s\n' "${!val[@]}" | sort -n); do
        [ $(( 100 * ${val[$cpu]} )) -ge $(( 85 * best )) ] && out+=" $cpu"
    done
    echo "pick_core: performance cores:${out} (from $method)" >&2
    echo $out
}

# Samples /proc/stat for 1 s and prints the best cpu number (first thread of the idlest physical *performance* core).
# Only performance cores are candidates (see detect_perf_cpus). Candidates are ranked by: core load (5% buckets) -> highest max frequency -> lowest load -> highest cpu number.
pick_core() {
    local -A i1=() t1=()
    local cpu user nice sys idle iowait irq softirq steal rest di dt b f sl allowed perf table="" result
    allowed=" $(expand_list "$(awk '/^Cpus_allowed_list:/ {print $2}' /proc/self/status)") "
    perf=" $(detect_perf_cpus) "
    while read -r cpu user nice sys idle iowait irq softirq steal rest; do
        cpu=${cpu#cpu}
        i1[$cpu]=$(( idle + iowait )); t1[$cpu]=$(( user + nice + sys + idle + iowait + irq + softirq + steal ))
    done < <(grep '^cpu[0-9]' /proc/stat)
    sleep 1
    while read -r cpu user nice sys idle iowait irq softirq steal rest; do
        cpu=${cpu#cpu}
        [[ $allowed == *" $cpu "* ]] || continue
        [[ $perf == *" $cpu "* ]] || continue            # skip efficiency cores
        di=$(( idle + iowait - ${i1[$cpu]:-0} ))
        dt=$(( user + nice + sys + idle + iowait + irq + softirq + steal - ${t1[$cpu]:-0} ))
        b=$(( dt > 0 ? 100 * (dt - di) / dt : 0 ))
        f=$(cat /sys/devices/system/cpu/cpu"$cpu"/cpufreq/cpuinfo_max_freq 2>/dev/null || echo 0)
        sl=$(cat /sys/devices/system/cpu/cpu"$cpu"/topology/thread_siblings_list 2>/dev/null || echo "$cpu")
        table+="$cpu $b $f $sl"$'\n'
    done < <(grep '^cpu[0-9]' /proc/stat)
    result=$(printf '%s' "$table" | choose_core)
    set -- $result
    if [ "${1:--1}" -lt 0 ]; then echo "pick_core: no usable performance core found (check taskset/cpuset limits)" >&2; return 1; fi
    echo "pick_core: cpu $1 (physical core load ${2}%)" >&2
    echo "$1"
}

detect_l3_mb() {          # detect_l3_mb <core>  -> prints the L3 size in MiB, or 32 if nothing can be found
    local core=$1 d s mb b
    for d in /sys/devices/system/cpu/cpu"$core"/cache/index*; do
        [ -r "$d/level" ] && [ "$(cat "$d/level")" = 3 ] || continue
        s=$(cat "$d/size" 2>/dev/null)                 # e.g. 32768K or 32M
        case $s in
            *K) mb=$(( ${s%K} / 1024 )) ;;
            *M) mb=${s%M} ;;
            *G) mb=$(( ${s%G} * 1024 )) ;;
            *)  mb=0 ;;
        esac
        [ "$mb" -gt 0 ] && { echo "$mb"; return; }
    done
    b=$(getconf LEVEL3_CACHE_SIZE 2>/dev/null)          # glibc fallback: bytes, 0 if unknown
    [ -n "$b" ] && [ "$b" -gt 0 ] && { echo $(( b / 1048576 )); return; }
    echo 32
}

if [ -n "$CORE" ]; then
    [[ $CORE =~ ^[0-9]+$ && -d /sys/devices/system/cpu/cpu$CORE ]] \
        || { echo "CORE=$CORE is not a valid CPU number" >&2; exit 2; }
    [ "$(cat /sys/devices/system/cpu/cpu$CORE/online 2>/dev/null || echo 1)" = 1 ] \
        || { echo "CPU $CORE is offline" >&2; exit 2; }
    taskset -c "$CORE" true 2>/dev/null \
        || { echo "cannot pin to CPU $CORE (check cpuset/cgroup limits)" >&2; exit 2; }
    echo "pick_core: pinned to CPU $CORE (set manually via CORE=$CORE, auto-pick skipped)" >&2
else
    CORE=$(pick_core) || exit 1
fi
L3_MB=$(detect_l3_mb "$CORE")
echo "L3 cache size used for the flush: ${L3_MB} MiB" >&2

report_free_mem() {       # free memory overall vs. free memory in contiguous blocks of >= 2 MiB (order >= 9, x86 4 KiB pages)
    local free huge
    free=$(awk '/^MemFree:/ { printf "%d", $2 / 1024 }' /proc/meminfo)
    huge=$(awk '{ for (i = 14; i <= NF; i++) mb += $i * 4 * 2^(i - 5) / 1024 } END { printf "%d", mb }' /proc/buddyinfo)
    echo "  free memory: ${free} MiB, of which in >=2 MiB blocks: ${huge} MiB" >&2
}

read_thp() {              # sets THP_ALLOC / THP_FALLBACK from /proc/vmstat (no external commands)
    local k v
    THP_ALLOC=0; THP_FALLBACK=0
    while read -r k v; do
        case $k in
            thp_fault_alloc)    THP_ALLOC=$v ;;
            thp_fault_fallback) THP_FALLBACK=$v ;;
        esac
    done < /proc/vmstat
}

flush_memory() {
    sync                                                                        # write out dirty pages so they can be dropped
    echo 3 > /proc/sys/vm/drop_caches                                           # page cache + dentries + inodes
    [ -w /proc/sys/vm/compact_memory ] && echo 1 > /proc/sys/vm/compact_memory  # defragment free memory (huge-page availability)
    sleep 1                                                                     # let the kernel settle
    report_free_mem
    # last step, immediately before the program starts: evict CPU caches on the pinned core
    # (write one byte per cache line over 4x the L3 size)
    taskset -c "$CORE" python3 -c "b = bytearray($L3_MB * 4 << 20); b[::64] = b'\x01' * (len(b) // 64)"
}

n=0
lines=()          # "<label> <n1> <n2> <n3> <n4> <n5>" per run
declare -A CRASHED=()   # label -> 1 if that program failed in any rep
FAILURES=()             # "<label> crashed (rep N): <reason>"

record_failure() {        # record_failure <label> <rep> <reason>
    CRASHED["$1"]=1
    FAILURES+=("$1 crashed (rep $2): $3")
    echo "ERROR: $1 crashed (rep $2): $3 -- continuing with the next run" >&2
}

describe_exit() {         # describe_exit <exit status> -> prints a human-readable reason
    local rc=$1 sig
    if [ "$rc" -gt 128 ] && sig=$(kill -l $(( rc - 128 )) 2>/dev/null) && [ -n "$sig" ]; then
        echo "killed by signal $(( rc - 128 )) (SIG$sig), exit status $rc"
    elif [ "$rc" -eq 127 ]; then echo "command not found, exit status 127"
    elif [ "$rc" -eq 126 ]; then echo "command not executable, exit status 126"
    else echo "exited with status $rc"
    fi
}

# run_program <index into PROGRAMS> <rep>
run_program() {
    local entry=${PROGRAMS[$1]} rep=$2 label cmd out err line argv a0 f0 rc reason last capped=0 ml
    label=${entry%%|*}
    cmd=${entry#*|}
    cmd=${cmd//\{slots\}/$SLOTS}
    cmd=${cmd//\{bucket\}/$BUCKET}
    cmd=${cmd//\{insert\}/$INSERT}
    cmd=${cmd//\{search\}/$SEARCH}
    read -ra argv <<< "$cmd"
    out="$OUTDIR/result_${label}_r${rep}.txt"
    err="$OUTDIR/result_${label}_r${rep}.err"
    if [ "$MEM_LIMIT_GIB" -gt 0 ]; then
        for ml in "${MEM_LIMITED[@]}"; do [ "$ml" = "$label" ] && capped=1; done
    fi
    echo "[$(( ++n ))/$(( REPS * N ))] $label (rep $rep)$( [ "$capped" = 1 ] && echo "  [address-space cap ${MEM_LIMIT_GIB} GiB]" )" >&2
    flush_memory
    read_thp; a0=$THP_ALLOC; f0=$THP_FALLBACK
    if [ "$capped" = 1 ]; then
        ( ulimit -v $(( MEM_LIMIT_GIB * 1024 * 1024 )) || { echo "cannot set the ${MEM_LIMIT_GIB} GiB address-space limit (ulimit -v)" >&2; exit 125; }
          exec taskset -c "$CORE" "${argv[@]}" ) > "$out" 2> "$err"
    else
        taskset -c "$CORE" "${argv[@]}" > "$out" 2> "$err"
    fi
    rc=$?
    read_thp
    if [ -s "$err" ]; then cat "$err" >&2; else rm -f "$err"; fi     # replay the program's stderr
    echo "  THP faults during run: +$(( THP_ALLOC - a0 )) huge, +$(( THP_FALLBACK - f0 )) fell back to 4 KiB" >&2
    if [ "$rc" -ne 0 ]; then
        reason=$(describe_exit "$rc")
        last=$(tail -n 1 "$err" 2>/dev/null | cut -c1-200)
        [ -n "$last" ] && reason+="; last stderr line: $last"
        [ "$capped" = 1 ] && reason+="; ${MEM_LIMIT_GIB} GiB address-space cap (MEM_LIMIT_GIB) was in effect"
        record_failure "$label" "$rep" "$reason (output in $out)"
        return 0
    fi
    line=$(grep -m1 -E '^[^[:space:]]+:([[:space:]]+[0-9.eE+-]+){5}' "$out") || {
        record_failure "$label" "$rep" "exited normally but printed no summary line (output in $out)"
        return 0
    }
    lines+=("$label ${line#*:}")
}

# stable clocks
for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    [ -w "$g" ] && echo performance > "$g"
done
THP=/sys/kernel/mm/transparent_hugepage/enabled
thp_old=$(sed 's/.*\[\(.*\)\].*/\1/' "$THP" 2>/dev/null)
restore_thp() { [ -n "$thp_old" ] && [ -w "$THP" ] && echo "$thp_old" > "$THP"; }
trap restore_thp EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
case $THP_MODE in never|madvise|always) ;; *) echo "THP_MODE must be never, madvise or always (got: $THP_MODE)" >&2; exit 2 ;; esac
if [ -w "$THP" ]; then
    echo "$THP_MODE" > "$THP"                # one THP mode for every program
else
    echo "WARNING: cannot change THP setting; programs that ask for huge pages may get them while others do not" >&2
fi
echo "THP setting: $(cat "$THP") (was: $thp_old)" >&2

if [ "$MALLOC_THP" = 1 ]; then
    export GLIBC_TUNABLES="${GLIBC_TUNABLES:+$GLIBC_TUNABLES:}glibc.malloc.hugetlb=1"
    [ "$THP_MODE" = never ] && echo "WARNING: MALLOC_THP=1 has no effect with THP_MODE=never" >&2
    echo "GLIBC_TUNABLES=$GLIBC_TUNABLES" >&2
fi
echo "Load average: $(cut -d' ' -f1-3 /proc/loadavg)" >&2
echo "Slots (hat-trie): $SLOTS  Bucket limit (hat-trie): $BUCKET" >&2
echo "Insert file: $INSERT   Search file: $SEARCH" >&2
echo "Programs ($N): ${LABELS[*]}   Reps: $REPS   Address-space cap: $( [ "$MEM_LIMIT_GIB" -gt 0 ] && echo "${MEM_LIMIT_GIB} GiB on ${MEM_LIMITED[*]}" || echo none )" >&2

# rotate the starting program each repetition so every program runs in every position
for rep in $(seq 1 "$REPS"); do
    for (( k = 0; k < N; k++ )); do
        run_program $(( (k + rep) % N )) "$rep"
    done
done

# per-run summary lines, grouped by program in PROGRAMS order
for label in "${LABELS[@]}"; do
    printf '%s\n' "${lines[@]}" | awk -v l="$label" '$1 == l { $1 = ""; print l ":" $0 }'
done
echo "-----------------------------------------------------------"
# programs that crashed even once are left out of the averages
good_lines=()
for l in "${lines[@]}"; do
    [ -n "${CRASHED["${l%% *}"]:-}" ] || good_lines+=("$l")
done
# average of the five numbers per program, name padded and columns right-aligned to the widest entry
# (the last two print as integers when identical across runs)
[ "${#good_lines[@]}" -gt 0 ] && printf '%s\n' "${good_lines[@]}" | awk -v order="${LABELS[*]}" '
    { n[$1]++; for (i = 2; i <= 6; i++) sum[$1, i] += $i }
    END {
        m = split(order, labs, " ")
        for (j = 1; j <= m; j++) {
            lab = labs[j]; if (!(lab in n)) continue
            rows++; name[rows] = lab ":"
            if (length(name[rows]) > nw) nw = length(name[rows])
            for (i = 2; i <= 6; i++) {
                v = sum[lab, i] / n[lab]
                c = sprintf((i <= 4) ? "%.3f" : ((v == int(v)) ? "%.0f" : "%.3f"), v)
                cell[rows, i] = c
                if (length(c) > w[i]) w[i] = length(c)
            }
        }
        for (r = 1; r <= rows; r++) {
            line = sprintf("%-" nw "s", name[r])
            for (i = 2; i <= 6; i++) line = line sprintf("  %" w[i] "s", cell[r, i])
            print line
        }
    }'
if [ "${#FAILURES[@]}" -gt 0 ]; then
    echo "-----------------------------------------------------------"
    for f in "${FAILURES[@]}"; do echo "CRASH DETECTED:  $f -- excluded from the averages"; done
fi
echo "------------------------------------------------------------"
echo "Done. Full output of each run is in $OUTDIR/" >&2
