#
# Project: HAT-trie NG
# Version: 1.0
# File:    gen_ids.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""gen_ids.py - generate N unique keys, one per line.

  ./gen_ids.py COUNT [mongo|sha|sha4096] [-o FILE]

mongo (default): MongoDB ObjectId-style, 24 hex chars
  4 bytes timestamp (big-endian seconds) + 5 bytes per-writer random + 3 bytes per-writer counter

sha: SHA-512 hex digests, 128 hex chars

sha4096: 4096 hex chars (32 concatenated SHA-512 hex digests)

Uniqueness:
  mongo: a duplicate needs the same writer to wrap its 24-bit counter within a single
         second. Aggregate rate is capped at 1M/s, so that cannot happen.
  sha:   each digest is sha512(per-run random salt + unique 64-bit counter). Inputs are
         unique by construction, so outputs are unique unless SHA-512 itself collides.
  sha4096: each key consists of 32 SHA-512 digests generated from unique counters.
           Inputs are unique by construction.
"""
import argparse
import hashlib
import os
import random
import struct
import sys
import time

CHUNK = 100_000  # lines buffered at a time, memory use stays constant


def mongo_chunks(count, writers, rate):
    rng = random.Random()
    procs = set()
    while len(procs) < writers:
        procs.add(os.urandom(5).hex())
    procs = list(procs)
    ctrs = [rng.getrandbits(24) for _ in procs]
    t = max(0.0, int(time.time()) - count / rate)
    expo, randrange, nw = rng.expovariate, rng.randrange, len(procs)

    done = 0
    while done < count:
        n = min(CHUNK, count - done)
        out = []
        for _ in range(n):
            t += expo(rate)
            w = randrange(nw)
            c = ctrs[w]
            out.append(f"{int(t):08x}{procs[w]}{c:06x}")
            ctrs[w] = (c + 1) & 0xFFFFFF
        done += n
        yield "\n".join(out) + "\n", done


def sha_chunks(count):
    salt = os.urandom(16)
    sha512 = hashlib.sha512
    pack = struct.Struct(">Q").pack

    for start in range(0, count, CHUNK):
        end = min(start + CHUNK, count)
        out = [sha512(salt + pack(i)).hexdigest() for i in range(start, end)]
        yield "\n".join(out) + "\n", end


def sha4096_chunks(count):
    salt = os.urandom(16)
    sha512 = hashlib.sha512
    pack = struct.Struct(">Q").pack

    for start in range(0, count, CHUNK):
        end = min(start + CHUNK, count)
        out = [
            "".join(
                sha512(salt + pack(i * 32 + j)).hexdigest()
                for j in range(32)
            )
            for i in range(start, end)
        ]
        yield "\n".join(out) + "\n", end


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("count", type=int, help="number of unique keys to generate")
    ap.add_argument("kind", nargs="?", default="mongo",
                    choices=["mongo", "sha", "sha4096"],
                    help="key type (default: mongo)")
    ap.add_argument("-o", "--output", default=None,
                    help="output file (default depends on key type)")
    ap.add_argument("-w", "--writers", type=int, default=8,
                    help="mongo only: simulated writer processes (default 8)")
    ap.add_argument("-r", "--rate", type=float, default=10.0,
                    help="mongo only: average inserts/sec across all writers (default 10)")
    args = ap.parse_args()

    if args.count < 1:
        ap.error("count must be >= 1")

    if args.kind == "mongo":
        if not 0 < args.rate <= 1_000_000:
            ap.error("--rate must be in (0, 1000000] to guarantee uniqueness")
        if args.writers < 1:
            ap.error("--writers must be >= 1")
        chunks = mongo_chunks(args.count, args.writers, args.rate)
        default_out = "mongo_ids.txt"

    elif args.kind == "sha":
        chunks = sha_chunks(args.count)
        default_out = "sha512_ids.txt"

    else:
        chunks = sha4096_chunks(args.count)
        default_out = "sha4096_ids.txt"

    out_path = args.output or default_out
    next_report = 10_000_000

    with open(out_path, "w", buffering=1 << 20) as f:
        for text, done in chunks:
            f.write(text)
            if done >= next_report:
                print(f"{done}/{args.count}", file=sys.stderr)
                next_report += 10_000_000

    print(f"wrote {args.count} {args.kind} keys to {out_path}", file=sys.stderr)


if __name__ == "__main__":
    main()
