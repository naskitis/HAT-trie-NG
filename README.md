<!--
  Project: HAT-trie NG
  Version: 1.0
  File:    README.md

  Copyright (C) 2026 Dr. Nikolas Askitis

  This file is part of HAT-trie NG.

  Licensed under the GNU General Public License
  version 3.0 only (GPL-3.0-only). See LICENSE for details.
  SPDX-License-Identifier: GPL-3.0-only
-->

# HAT-trie NG vs ART: an empirical study of space, speed and scale for in-memory string caches

This repository contains my implementation of a modernised, single-threaded HAT-trie, designed for use in production, which I call the HAT-trie NG (i.e., New Generation). It also contains my own ART (Adaptive Radix Tree) implementation, a modernised version of my cache-conscious hash table (the Array Hash NG), and a benchmark harness. The results compare the HAT-trie NG against my ART and four third-party ART implementations on 17 datasets of up to 800 million keys, with the Array Hash NG included for perspective on performance outside the realm of tries. The aim is to give you empirical data to help decide which data structure to use, and when.

#### Licensing, Commercial Licensing and Consulting

This project is licensed under the GNU General Public License v3.0 (GPL-3.0-only). See [LICENSE](LICENSE) for the complete licence terms.
Commercial licensing is available for organisations that require alternative licensing arrangements, including proprietary integration, closed-source modifications and commercial distribution without the obligations of the GPL.
Custom development, specialised data-structure variants, performance optimisation and technical consulting may also be available. 
For commercial licensing and consulting enquiries, please contact:

**Dr. Nikolas Askitis**

**Email:** askitisn@gmail.com


<br />

## 1. Motivation

A production SaaS platform connects many micro-services using Kafka, a FreeBSD NAS and MongoDB. At any moment there can be thousands of Kafka workers running in containers, issuing queries such as: given a file inode, find its absolute path on the NAS, its MongoDB primary key or its SHA fingerprint; or given a path or primary key, find the inode or fingerprint. Frequently accessed data should be cached to reduce resource contention and improve responsiveness. The cache is volatile and optional: if it goes offline the platform keeps running, only slower.

Off-the-shelf options exist (Redis, for example), but licensing changes are a business risk, server RAM prices have climbed sharply, and Redis carries features a cache does not need. We may also need several instances on one machine or in pods. So I wanted something simple, highly space-efficient and fit for purpose: an in-memory key-value data structure.

Requirements:

- Variable-length null-terminated keys up to 4096 bytes; UTF-8.
- A 64-bit payload per key.
- Insert, search, update and delete. Thread-safety is not required (a wrapper can add it); single-threaded performance matters more.
- KISS: no persistence, clustering, sharding, dashboards, etc.
- **Space efficiency is king** (RAM is at a premium), followed by **search speed** (that is the purpose of a cache), then insert speed (it can't be too slow).
- Sorted (or partially sorted) access is preferred, but not a priority here.

That list rules out hash tables, among others. The HAT-trie came to mind, but my original implementation (in 2006) was built for academic experiments and publication: ASCII-7 only, no payloads, limited API. It was not fit for production use. That led me to the ART, introduced by Viktor Leis, Alfons Kemper and Thomas Neumann in *The Adaptive Radix Tree: ARTful Indexing for Main-Memory Databases* (ICDE 2013). Several high-quality ART implementations exist and most meet the requirements.

**The problem:** I had to justify the choice in a business case and sign off on it. The ART paper does not compare against the HAT-trie, and I could not find credible empirical data online that does. So I re-implemented the HAT-trie from scratch to meet the requirements above and called it the HAT-trie NG; and then ran the comparison myself. The HAT-trie NG is a modernised Pure HAT-trie (as described in my PhD thesis). I chose the pure HAT-trie for its overall simplicity, rather than the more advanced (and possibly superior) Hybrid HAT-trie or the HAT+trie, described in my VLDB Journal article. I also wrote my own ART and included four third-party ARTs as controls and baselines. 

---

### 1.1 Overview of findings

If your keys are very long **and** you cannot tune the HAT-trie NG (or your keys are longer than 32,767 bytes, which my current implementation does not support), then the ARTs may be a better out-of-the-box choice. Tuning means providing two configuration numbers (slots and bucket capacity) at runtime, that is, when you initialise the HAT-trie NG in your application. Outside these conditions, however, the empirical data (within the scope of this study) provides no clear advantage for using any of the ARTs tested. Where the ARTs looked favourable (i.e., long keys averaging ~1.4 KiB, keys of exactly 4 KiB, keys averaging ~11 KiB, and to some extent, sorted builds), a tuned HAT-trie NG could rival, match or beat them in space, build, search and delete. The only exception was the somewhat extreme case of keys averaging ~11 KiB. There, tuning allowed the HAT-trie NG to effectively rival all of the ARTs in space, search and delete (coming within ~7%, or ~2-3% with AVX2 on search and delete), but it remained slower to build (~24% slower than the best ART). To put this into perspective, the tuned HAT-trie NG built in 6.9s and searched in 3.4s (requiring 56,870 MiB of RAM), versus the best ART at 5.6s to build and 3.2s to search (56,808 MiB), and the slowest ART at 9.0s and 4.5s (56,775 MiB). A similar pattern was observed for delete: 3.9s for the HAT-trie NG versus 3.6s for the best ART that frees memory on delete, and 4.9s for the slowest ART (ARTSync, which does not release all of its memory). Interestingly, in these examples the tuned HAT-trie NG stayed within the performance range of the ARTs; it did not deviate significantly from them.

By contrast, the ARTs were shown to incur significant performance and memory overheads, particularly under skewed access (i.e., repeated searches), which is a typical access pattern for a cache. For example, in a setting that favours the ARTs (non-skewed access), the most space-efficient ART required 54,308 MiB of memory and around 37 seconds to search 800<abbr title="Million">M</abbr> unique MongoDB keys, whereas the equivalent **untuned** HAT-trie NG required 24,353 MiB and around 18 seconds. Given the empirical data presented, I could not endorse the use of the ART in my business case. I recommend the HAT-trie NG. 

That said, I included the cache-conscious hash table (i.e., the array hash) in the benchmarks below, to give you some perspective of performance outside the realm of trie-based data structures. I re-implemented my original academic version of the array hash (2005), making it suited for production use; I call it the Array Hash NG. It is provided in this repo and is effectively a drop-in replacement for the HAT-trie NG &mdash; for when you do not need sorted (or partially sorted) access to keys. Note, however, that I do not discuss or directly compare the ARTs and the HATs to the array hash in the document below, as the array hash is not a like-for-like data structure (i.e., it cannot provide efficient sorted access). Nonetheless, I provide the empirical data (for space, build and search) in the tables for you to compare, over a selection of hash slot values.

As mentioned, the inclusion of the array hash was for broadening perspective only, but the empirical results are interesting in that, depending on the type of data used, the array hash might be an option worth considering. Take the example above involving keys with an average length of ~11 KiB. Given enough slots, the array hash can surpass the performance of all of the ARTs and the HAT-trie NG, while approaching (and in some cases rivalling) their space-efficiency. (I did not benchmark deletion, as it is outside the scope of this document.) There were other examples where the array hash demonstrated outstanding performance relative to the ARTs and the HATs too. The empirical data made me contemplate whether to recommend the Array Hash NG instead of the HAT-trie NG for my business case. I decided to endorse the HAT-trie NG, however, due to its better overall diversity of performance (especially for the type of data that we need to process: MongoDB keys, inodes, etc.), along with its capacity for efficient sorted access (if the need arises). Furthermore, we won't be dealing with keys longer than 4096 bytes, so the performance advantage offered by the array hash with longer keys is effectively moot in my case. Nonetheless, these results are interesting, so I invite you to study the empirical data below. I hope this information helps you make an informed decision for your project.

#### 1.1.1 Short and medium keys (up to ~128 bytes)

The table compares the stock HAT-trie NG (512/8K) against the best ART for each metric: the best of ART (malloc), LibART, ARTSync, Blart and UnoDB. ART (arena) is not counted as a "best ART"; where it is compared, the text says so explicitly. For delete, the comparison is against the best ART that frees memory on delete (ART (malloc), LibART, UnoDB or Blart).

| Metric&nbsp;(keys&nbsp;of&nbsp;up&nbsp;to&nbsp;~128&nbsp;bytes) | HAT-trie NG | ART |
|--------|----------|-----|
| **Space** | ★ Best (~38-64% less memory on keys of up to ~30 bytes; ~8% less at 128 bytes) | Not recommended |
| **Insert (build) speed** | ★ Best (1.3-2.5x faster on unsorted and skewed data).<br>**Sorted input:** ART (arena) is 10-22% faster than stock (e.g. 1.59s vs 2.05s) and ART (malloc) 2-9% faster on 3.6 and 3.7. A tuned HAT-trie NG (1.5K-2K slots) is within 1-4% of ART (arena) and faster than ART (malloc). | On sorted data, ART (arena) (and, narrowly, ART (malloc)) can build faster than the stock HAT-trie NG, due to its arena allocator. Not recommended otherwise. |
| **Search speed** | ★ Best (1.5-3.2x faster; a tie on the tiny 3.9 dataset) | Moderate to Poor |
| **Skewed (repeated) search** | ★ Best (2.5-3.2x faster than every ART) | Not recommended |
| **Delete (self-delete)** | ★ Best: 1.2-2.6x faster than the best ART that frees memory (keys of up to ~30 bytes), and 1.7x and 3.6x faster at 600M and 800M keys | Moderate to Poor |
| **SHA512 keys (128 bytes)** | ★ Best. The stock HAT-trie NG is smaller and faster to search than every ART, and faster to build than every ART except ART (arena) (46.3s vs 38.5s).<br>A tuned HAT-trie NG (4K/8K) also builds faster than ART (arena) (21.3s). | Only ART (arena) builds faster than the stock HAT-trie NG, due to its arena allocator. Not recommended otherwise. |
<br />

#### 1.1.2 Long keys (~1.4 KiB, 4 KiB and ~11 KiB)

The same comparison applies: the stock HAT-trie NG (512/8K) against the best ART for each metric (ART (arena) excluded unless stated), and for delete against the best ART that frees memory on delete (ART (malloc), LibART, UnoDB or Blart).

| Metric&nbsp;(keys&nbsp;of&nbsp;~1.4&nbsp;to&nbsp;~11&nbsp;KiB) | HAT-trie NG | ART &nbsp; |
|--------|----------|-----|
| **Long keys (~1.4 KiB avg.)** | ★ **Tuned (16K/8K):** best, by 1.01-1.13x.<br>**Stock:** not recommended: 8% larger, 4.0x slower to build and 2.1x slower to search than the best ART. | ★ Best out-of-the-box in space, build and search |
| **Long keys (every key 4 KiB)** | ★ **Tuned (6K/2K):** best in build and search, by 1.29x and 1.35x; space is a tie (27,680 MiB vs 27,690 MiB for ARTSync).<br>**Stock:** not recommended: 5% larger, 3.0x slower to build and 1.3x slower to search than the best ART. | ★ Best out-of-the-box in space, build and search |
| **Very long keys (~11 KiB avg.)** | **Tuned (~15K/2K):** can rival the ARTs in space and search, but not in build. It uses ~0.2% more memory than the smallest ART (56,870 MiB vs 56,775 MiB for ARTSync) and is ~6% slower to search than the best ART (ART (malloc): 3.44s vs 3.24s; ~2% slower with AVX2: 3.31s), but ~24% slower to build than ART (malloc) (6.90s vs 5.55s; ART (arena): 5.58s).<br>**Stock (512/8K):** not recommended: 6% larger, 12.3x slower to build (68.01s vs 5.55s) and 1.3x slower to search than the best ART. | ★ Best out-of-the-box in space, build and search |
| **Delete long keys (~1.4 KiB avg.)** | **Tuned (16K/8K):** on par: 6.40s, the same as ART (malloc) (6.36s) and 5% behind LibART (6.09s).<br>**Stock:** not recommended: 3.2x slower than the best ART that frees memory. | ★ Best out-of-the-box (ART (malloc), LibART, Blart) |
| **Delete long keys (every key 4 KiB)** | ★ **Tuned (6K/2K):** best: 2.63s, 1.17x faster than the best ART that frees memory.<br>**Stock:** not recommended: 2.0x slower than the best ART that frees memory. | ★ Best out-of-the-box (ART (malloc), LibART, Blart) |
| **Delete long keys (~11 KiB avg.)** | **Tuned (~15K/2K):** almost on par: 1.07x slower than the best ART that frees memory (LibART), at 3.89s vs 3.63s (AVX2: 1.03x, 3.75s).<br>**Stock (512/8K):** not recommended: 2.5x slower than the best ART that frees memory (LibART). | ★ Best out-of-the-box (ART (malloc), LibART, Blart) |
| **Keys longer than 32,767 bytes** | Not supported by my current implementation (it uses 2-byte length encoding) | Usually supported, but depends on the implementation |
<br />

#### 1.1.3 Summary

- **Keys with an average length of up to ~30 bytes:** the stock HAT-trie NG (512 slots / 8K bucket capacity) used **1.6-2.8x less memory** than the best ART, **searched 1.5-3.2x faster** (2.1x faster than the best ART at 800M keys, and 4.2-24x faster than the four ARTs whose vsize exceeded the machine's 64 GiB of RAM, which swapped), and **built 1.3-2.5x faster** on unsorted and skewed data (1.3-1.8x on inodes and MongoDB keys). The exceptions observed were with sorted input, where ART (arena), due to its memory allocator, built 10-22% faster than the stock HAT-trie NG (e.g. 1.59s vs 2.05s on the sorted host names dataset; ART (malloc) was also 2% and 9% faster on the sorted page titles and sorted host names) but required 1.8-2.0x the space, and with the tiny 0.7M-key login names dataset (3.9), where every build took only 0.03-0.06s, the HAT-trie NG tied with ART (malloc) (0.04s), and only ART (arena) was faster (0.03s). Increase the number of slots per bucket and the sorted-input advantage largely disappears, while the HAT-trie NG still needs less memory and searches faster than every ART.
- **Skewed (repeated) searches:** a typical cache pattern; the stock HAT-trie NG was **2.5-3.2x faster** than every ART.
- **Delete (self-delete):** (a self-delete deletes every key using the same dataset that built the index). On keys with an average length of up to ~30 bytes, the stock HAT-trie NG was **1.2-2.6x** faster than the best ART that frees memory on delete (usually LibART), and 1.7x and 3.6x faster at 600M and 800M keys. On long keys the ARTs that free memory on delete, however, were faster than the stock HAT-trie NG (which was 3.2x slower for ~1.4 KiB average length keys, 2.0x slower for 4 KiB keys and 2.5x slower for ~11 KiB); a tuned HAT-trie NG closes most of that gap (on par at ~1.4 KiB, 1.17x faster at 4 KiB, and around 1.07x slower (1.03x with AVX2) at ~11 KiB). ART (arena) and ARTSync do not release all memory when deleting, so they are shown separately (†).
- **Keys with an average length of ~128 bytes (SHA512 hex):** the stock HAT-trie NG was smaller (26,381 MiB vs 28,792 MiB for the best ART), searched faster (25.0s vs 27.9s) and built faster (46.3s) than every ART except ART (arena) (38.5s, which is not directly comparable because its allocator never releases memory). A tuned HAT-trie NG (4K/8K) was faster than every ART in build (21.3s, even versus ART (arena)) and search (14.7s), and still smaller (27,006 MiB).
- **Keys of exactly 4 KiB (SHA512x32 hex, 7M keys):** at stock settings the ARTs win (11.08s vs 3.64s to build for ART (malloc), or 3.48s for ART (arena); 3.67s vs 2.84s to search, and 5% more memory than ARTSync's 27,690 MiB). With 6K/2K, however, the HAT-trie NG was level with the smallest ART in space (27,680 MiB), 1.29x faster to build (2.82s vs 3.64s) and 1.35x faster to search (2.10s vs 2.84s) than the best ART.
- **Keys with an average length of ~1.4 KiB or more:** at stock HAT-trie NG settings, the ARTs win. This is a configuration issue, however: raise the number of slots per bucket (and, for very long keys, lower the bucket capacity) and the HAT-trie NG matches or beats every ART tested for keys with an average length of ~1.4 KiB, and comes within ~6% on search (~2% with AVX2) for keys with an average length of ~11 KiB (i.e., 3.44s vs 3.24s), although it remains ~24% slower to build there (6.90s vs 5.55s). See the [tuning guide](#42-tuning-the-hat-trie-ng).

### 1.2 Bindings

I have provided a `language_bindings` directory in this repository that let you use the HAT-trie NG in several popular programming languages with minimal effort (note, use the following commands at your own discretion). Once you navigate into this directory, type `make` and it will ask you to install required packages and whether to build thread-safe bindings (default), or single-threaded ones (which can be more efficient).  Once compiled, navigate into the `example-bindings` directory, pick the language you want to use, copy across the binding files and their license file, use the example code provided and start using the HAT-trie NG without having to re-implement it in another programming language. The current languages supported are:

- PHP
- C#
- Java
- Node.js
- JavaScript (front-end via WebAssembly)
- R
- MATLAB
- Zig
- Elixir
- Python
- Go
- Rust
- C/C++ (directly via the `.a` or `.o` files)

All of these bindings wrap the compiled C implementation of the HAT-trie NG, using native mechanisms or an FFI (foreign function interface), so that each language can communicate with it. You can find these in the `bindings` directory. 

**NOTE:** These bindings are not designed for benchmarking as they do add some overhead. For benchmarking (or for high performance usage), I recommend using a C application and compiling it together with the HAT-trie NG .a file. That said, I have taken care to make the bindings relatively efficient, and have included unit tests in the build process to assist. However, at the time of writing, I have not had time to test the bindings manually, so use them at your own discretion. I think they will serve as a good starting point and help you get up and running more quickly. For your reference, here are some preliminary performance indicators for some of the bindings, relative to the  C baseline. These results are an indication only; they are not intended to be used as a formal benchmark. Overhead is also relative to the C baseline.


#### a) Single-threaded bindings

Each figure is the best of 5 rounds, after a warm-up pass. The same C code is behind every line.

| Language | Insert | Search | Overhead (Insert / Search) | Interface / Notes |
|---|---:|---:|---:|---|
| C | 96 ns/op | 13 ns/op | — | — |
| Rust | 96 ns/op | 15 ns/op | (0 / +2) ns/op | extern "C", static |
| C# | 105 ns/op | 20 ns/op | (+9 / +7) ns/op | P/Invoke |
| Java | 102 ns/op | 20 ns/op | (+6 / +7) ns/op | Panama FFM |
| Python | 146 ns/op | 43 ns/op | (+50 / +30) ns/op | Extension |
| Python | 617 ns/op | 568 ns/op | (+521 / +555) ns/op | ctypes |
| PHP | 108 ns/op | 23 ns/op | (+12 / +10) ns/op | Extension |
| PHP | 255 ns/op | 167 ns/op | (+159 / +154) ns/op | FFI |
| Node.js | 159 ns/op | 62 ns/op | (+63 / +49) ns/op | Addon |
| Node.js | 166 ns/op | 276 ns/op | (+70 / +263) ns/op | koffi |
| Go | 123 ns/op | 42 ns/op | (+27 / +29) ns/op | cgo |
| Elixir | 134 ns/op | 42 ns/op | (+38 / +29) ns/op | NIF |
| R | 120 ns/op | 27 ns/op | (+24 / +14) ns/op | .Call, vectorised, raw keys |



#### b) Thread-safe bindings 

Each figure is the best of 5 rounds, after a warm-up pass. The same C code is behind every line.

| Language | Insert | Search | Overhead (Insert / Search) | Interface / Notes |
|---|---:|---:|---:|---|
| C | 104 ns/op | 20 ns/op | — | — |
| Rust | 104 ns/op | 21 ns/op | (0 / +1) ns/op | extern "C", static |
| C# | 110 ns/op | 26 ns/op | (+6 / +6) ns/op | P/Invoke |
| Java | 108 ns/op | 24 ns/op | (+4 / +4) ns/op | Panama FFM |
| Python | 152 ns/op | 45 ns/op | (+48 / +25) ns/op | Extension |
| Python | 630 ns/op | 583 ns/op | (+526 / +563) ns/op | ctypes |
| PHP | 114 ns/op | 28 ns/op | (+10 / +8) ns/op | Extension |
| PHP | 264 ns/op | 172 ns/op | (+160 / +152) ns/op | FFI |
| Node.js | 163 ns/op | 68 ns/op | (+59 / +48) ns/op | Addon |
| Node.js | 177 ns/op | 283 ns/op | (+73 / +263) ns/op | koffi |
| Go | 156 ns/op | 52 ns/op | (+52 / +32) ns/op | cgo |
| Elixir | 144 ns/op | 48 ns/op | (+40 / +28) ns/op | NIF |
| R | 127 ns/op | 31 ns/op | (+23 / +11) ns/op | .Call, vectorised, raw keys |

<br />

### 1.3 Thread-safe wrapper

The `thread_safe_wrapper` directory contains a lightweight thread-safe (`_ts`) wrapper for the single-threaded HAT-trie NG. It adds a readers/writers lock around the existing API, allowing multiple threads to safely share a single trie. The underlying HAT-trie NG source code is not modified. Programs that need thread safety simply use the `_ts` API, with the only synchronisation cost being one lock acquisition and release per operation. This deliberately simple approach allows concurrent searches while ensuring that modifications (inserts, updates and removals) are performed exclusively. It is particularly well suited to read-heavy workloads, such as caches, where searches greatly outnumber modifications. See `thread_safe_wrapper/README.md` for further discussion of the pros and cons of fine-grained locking, along with implementation details, API documentation and usage examples.

<br />

## 2. Experiment details

### 2.1 The HAT-trie NG and its parameters

The HAT-trie NG has two run-time parameters, set at initialisation (no code changes needed): the **number of slots per bucket** and the **bucket capacity** (maximum strings per bucket). The stock settings, from my 2007 publication, are **512 slots and 8192 strings**, chosen using hardware of that era (i.e., a Pentium 4). Results are labelled `slots/capacity`, where K = 1024: `HAT-trie NG 512/8K` is stock, and `HAT-trie NG 3K/8K` is a tuned HAT-trie NG with 3072 slots and 8192 strings. Strings are distributed among slots in a bucket using a hash function, and the average distribution can be derived from *capacity / slots* (i.e. 16 strings on average per slot for the stock HAT-trie NG). This is called the **average load factor**. Like any hash table, lowering it makes long strings cheaper to process at the cost of more memory. The HAT-trie NG can also be built for the host CPU (the `native` binary), which on this CPU (i.e., Intel i9 14900K) enables AVX2 (32-byte SIMD) for long-key comparison. The gain is generally small, however, so unless a row is marked `(AVX2)`, results use the default build (16-byte SSE2) - which is the case for the results of the array hash table too. 

### 2.2 My ART implementation: malloc vs arena

Both builds use the same node and leaf layouts and the same algorithm; they differ only in how memory is obtained.

| | malloc build | arena build |
|---|---|---|
| Node allocation | `calloc` per node | bump pointer in an `mmap`ed 64 MiB block, zeroed with `memset` |
| Leaf allocation | `malloc` per leaf | bump pointer, rounded to 8 bytes |
| Per-allocation overhead | glibc chunk header plus rounding to 16 bytes (~8-16 bytes each) | none |
| Outgrown nodes (4 -> 16 -> 48 -> 256) | `free` | recycled via per-type free lists |
| Returning memory | `free`/trim can give it back | only when the whole tree is destroyed |
| Deleting a key | the leaf is `free`d, as is any emptied node | the leaf is neither freed nor recycled; emptied or shrunk nodes go onto the free lists |
| Huge pages | only if glibc's tunable or system `always` mode applies | requested via `madvise(MADV_HUGEPAGE)` (needs THP mode `madvise` or `always`) |
| Out of memory | message and exit | message and exit |

The arena build is expected to be faster and smaller in general. For a fairer comparison with the HAT-trie NG, consider the malloc build, since the HAT-trie NG also manages its buckets using malloc. Note that the arena grabs 64 MiB blocks, so its vsize is inflated on very small datasets (e.g. 3.2, 3.4 and 3.9), and on a delete it neither frees nor recycles leaves (emptied or shrunk inner nodes go onto its free lists, and no memory is returned to the OS until the whole arena is destroyed).

### 2.3 Third-party ART implementations

I am not trying to compare every popular ART, just to have enough evidence to sign off on a decision. These four suffice as controls:

| Implementation | Language | Source | Version used | Licence | Program |
|---|---|---|---|---|---|
| libart (shown as LibART) | C | [armon/libart](https://github.com/armon/libart) | commit `301046804af165269e37da6725f5a4aec9ecc881` (2021-02-11; no tags) | BSD-3-Clause | `libart_bench` |
| ARTSynchronized (shown as ARTSync) | C++ | [flode/ARTSynchronized](https://github.com/flode/ARTSynchronized) | commit `f00003ec7991da09c3dfc1c84da97c1965106eb3` (2026-05-25; no tags) | Apache-2.0 | `artsync_bench` |
| blart | Rust | [blart on crates.io](https://crates.io/crates/blart) | 0.6.0 (2026-09-21; tag `v0.6.0`, commit `5f4e1f786e67e2f5a33028b4303f46b4ec120338`) | MIT OR Apache-2.0 | `blart_bench` |
| UnoDB | C++ | [unodb-dev/unodb](https://github.com/unodb-dev/unodb) | commit `89f52799743ec2093426bdcf7a7cbaaa95ca848c` (2026-10-07) | Apache-2.0 | `unodb_bench` |

- **libart** is a compact C implementation that other projects have reused and forked. It has the four node types, sorted child keys in Node4/Node16, an SSE2 lookup in Node16, and path compression with up to 10 inline prefix bytes (longer prefixes are verified at the leaf). Each leaf stores its whole key and every node and leaf is a separate `malloc`; `art_delete` frees the leaf and any emptied node, so deletes release memory. The wrapper passes the key length including the NUL terminator and stores a dummy non-NULL payload, because the library returns NULL for both "new key" and "NULL payload".
- **ARTSynchronized** is a C++ implementation by Florian Scheibner containing the sequential tree and two concurrent variants (optimistic lock coupling and ROWEX). Only the single-threaded `ART_unsynchronized::Tree` is benchmarked. The tree stores a 64-bit tuple ID per key and fetches keys through a callback, as a database index would, so the wrapper keeps its own copy of every new key (counted in the reported memory) and checks for existence before inserting. It uses oneTBB in its epoch code. I built it without the jemalloc that its CMake links by default (preliminary runs with jemalloc were not better for my use case), so every program uses glibc `malloc`. On delete, the library frees the removed tree nodes, but the wrapper never frees its key copies (they are bump-allocated from `malloc`ed 64 MiB chunks and are most of the memory for long keys), so ARTSync's delete times are not like-for-like (†). ARTSync also reported fewer keys deleted than inserted on four datasets (see 4.5).
- **blart** is a Rust ART with a `TreeMap` API over byte-string keys that must not be prefixes of one another. The wrapper uses NUL-terminated `CString` keys, so the tree owns a copy of every key (a duplicate insert allocates and frees one). It allocates through Rust's global allocator (glibc `malloc` here), needs Rust 1.85+, and is called from the C harness through a small C-ABI crate (`blart_ffi`). Removing a key frees the removed leaf and its key copy through the same allocator, so deletes release memory.
- **UnoDB** is a C++ ART library with single-threaded, mutex-protected and optimistic-lock-coupling variants. Only the single-threaded `unodb::db<unodb::key_view, std::uint64_t>` is benchmarked, with the NUL terminator included in the key and the 64-bit payload stored natively. It was built without its tests, benchmarks and statistics counters, and with AVX2 node search. Note, however, that its implementation differs slightly from what is described in the original ART publication (i.e., it uses single-value leaves and 7-byte pessimistic prefixes). UnoDB ran out of memory (RAM and swap) on four datasets (the SHA512 keys, the SHA512x32 keys and both long-path datasets); those entries are marked with a hyphen (-) in the tables. I spent some time looking into why UnoDB has high memory usage; my findings below are only preliminary and should not be considered correct or the root cause, and it is somewhat dependent on the data distribution too. What I found was that whenever art_policy::full_key_in_inode_path is true, every new leaf gets a full chain of inode_4 nodes covering the rest of the key. It appears to be how UnoDB is designed (at the time of writing). For Key = key_view and with no heap tag, full_key_in_inode_path is hard-wired to true (art_internal_impl.hpp ~L813, art_common.hpp ~L90–117). UnoDB encodes the entire key in the inode path and stores keyless leaves. Every insert into an inode with no matching child calls build_chain (art.hpp ~L1469–1570, art_internal_impl.hpp ~L5558). That creates one single-child inode_4 per 7 prefix bytes plus 1 dispatch byte for the whole remaining key. So there is no lazy expansion. A 128-byte random key past the first ~6 shared levels costs about 15 chain nodes. Extra memory scales linearly with key length. Truncating keys to 16 / 32 / 64 / 128 chars gave extra bytes per key over libart of 82 / 194 / 418 / 866, roughly 6–7 B per key byte. As such, UnoDB's key_view mode needs about 1 KiB per 128-byte random key, which may explain why it exhausted memory for some of the datasets used below. 

### 2.4 Test machine

- Intel i9-14900K
- Deepcool AK620 cooler; thermal throttling was not observed. Ambient temperature ~18-21°C
- MSI Z690 Tomahawk DDR4, BIOS version (7D32v1O)
- Stock BIOS settings used with the following changes:
  - Intel default performance profile
  - XMP profile enabled (memory settings explained in next main point)
  - CPU long-duration power limit time raised from 56s to 128s
  - Hyper-threading disabled
  - All efficiency cores were disabled
- 64 GB DDR4 (4 x 16 GB, G.Skill Ripjaws V F4-3600C16D-32GVKC kits)
  - XMP profile rated 3600 MHz CL16-16-16-39
  - Gear 1 selected and memory settings explicitly set to 3500 MHz at 1.360V in the BIOS
  - Memory validated with memtest86 over several hours
- Kingston KC3000 2 TB NVMe SSD
- Ubuntu 26.04.1 LTS configured with 64 GiB of swap, Linux kernel 7.3.7 compiled from kernel.org sources with default options, apart from explicitly setting the CPU governor to performance mode by default and enabling native compilation; used gcc 16.2.0 to compile from source
- GRUB flags: ro quiet splash audit=0 nmi_watchdog=0 mitigations=off isolcpus=domain,managed_irq,4 nohz_full=4 rcu_nocbs=4 irqaffinity=0-3,5-7

<details>
<summary>Optional: building the kernel on Ubuntu</summary>

The .config file used to build the kernel is provided as `.kernel_config`. Cryptographic certificate signatures that Ubuntu enables by default can prevent a custom kernel build. Disable them in `make menuconfig`, or:

```text
scripts/config --disable SYSTEM_TRUSTED_KEYS
scripts/config --disable SYSTEM_REVOCATION_KEYS
```

</details>

### 2.5 Methodology

All programs are run through the same harness (`bench_hat.sh` or `bench_art.sh`), which for every run:

- Pins the program to the reserved **performance core** with `taskset` (i.e., core 4), and sets the CPU governor to `performance`.
- Drops the page cache, compacts memory, and evicts the CPU caches on that core before each run.
- Uses one transparent-huge-page mode for all programs (`THP_MODE=madvise`) and gives malloc-based programs huge pages via glibc (`MALLOC_THP=1`).
- Rotates the order in which programs run across repetitions. All reported numbers are **averages over 2 runs**.
- Datasets are streamed, that is, a chunk of strings is read in (~1 MiB at a time), and then each string in the buffer is processed one at a time. We only measure (accumulate) the time taken for a data structure to process each string - not the time taken to read them from disk.

To reduce background noise I also ran `./quiet.sh` (provided), which turns off the GUI and other background services and drops to a single console: `sudo ./quiet.sh on`, then `sudo ./quiet.sh off` (or reboot) to restore. Use at your own discretion.

**Memory metric.** I report **vsize** (virtual memory size). This is measured after the data structure has been built and searched, and just before it is destroyed; so it reflects the data structure plus allocator, library and fragmentation overheads (arrays are dynamically resized), i.e. the total memory requested, not just what is resident (RSS). Vsize also lets results be compared with the data in my thesis and past literature. It represents the process's total virtual memory size, including the data structure, allocator, library and fragmentation overheads. It is not the same as resident memory (RSS), which is also provided in the full output of each run (`raw_benchmark_results/`).

**Search patterns.** *Self-search* means every key is searched using the same file that built the index. *Skewed search* uses a file with many repeated keys, which is the access pattern a cache sees in production.

**Self-delete.** For the delete experiment, each data structure is built from a dataset and then every key is deleted using the same dataset (i.e. a bulk-delete); the time to delete all keys is reported in seconds (only the delete time is used from these runs). The harness counts a key as deleted if it was found and removed. The HAT-trie NG, ART (malloc), LibART, UnoDB and Blart free the removed leaves and nodes with `free()`, so they are comparable with each other. Two do not release all memory on delete, so their delete times are **not like-for-like** (marked † in the tables) and can be much lower, especially for long keys: **ART (arena)** neither frees nor recycles leaves (emptied or shrunk inner nodes go onto free lists, and nothing returns to the OS until the whole arena is destroyed, see 2.2), and the **ARTSync** wrapper never frees the key copies it keeps (see 2.3). I confirmed this from the RSS after the delete: it dropped to a small value for the HAT-trie NG, LibART, UnoDB and Blart, but not for ART (arena) or ARTSync. Delete runs were separate runs from the build and search runs (same `bench_hat.sh` settings), so each dataset lists them in a separate table.

The datasets are too large to include; samples are shown in section 3.

### 2.6 Running it

To run the benchmarks, run `make`. Then:

```text
./bench_hat.sh datasets/distinct.dat datasets/skewed.dat                  # stock HAT-trie NG settings: <file to insert> <file to search>
./bench_hat.sh 16384 8192 datasets/distinct.dat datasets/skewed.dat       # tuned: <slots> <bucket capacity> <file to insert> <file to search>
./bench.sh 4194304 datasets/distinct.dat datasets/skewed.dat              # array hash table in array-hash-NG folder: <slots> <file to insert> <file to search>
```

Which programs run is controlled by the `PROGRAMS` list at the top of `bench_hat.sh` and in `bench_art.sh`; edit it to add or remove data structures. Output is one line per program (and run), then an averaged summary like this, for example (these results are illustrative only): 

```text
---------------------------------------------------------------
libart:               2090.208  5.941  39.521  28772169  751436074
ARTsync:              1460.034  6.333  37.058  28772169  751436074
blart:                3277.589  7.747  41.741  28772169  751436074
unodb:                2460.383  6.179  38.942  28772169  751436074
ART(malloc):          1935.405  5.374  38.240  28772169  751436074
ART(arena):           1603.536  4.370  38.203  28772169  751436074
HAT-trie NG(native):  814.439   3.825  13.287  28772169  751436074
HAT-trie NG:          813.600   3.697  13.183  28772169  751436074
----------------------------------------------------------------
```

The columns are: data structure, vsize (MiB), build time (s), search time (s), strings inserted, strings found. 
NOTE: `HAT-trie NG(native)` is the AVX2 build while the one labelled `HAT-trie NG` uses the default 16-byte SSE2 build; `ART (malloc)` and `ART (arena)` are my implementations also.

To run the third-party ARTs:

```text
cd other_ARTs
./install.sh
cd ../
ln -s other_ARTs/<executables> .
./bench_art.sh <dataset to insert> <dataset to search>
```

<br />

**Note on macOS compatibility:** The software was developed and tested primarily on an x86-64 Linux platform. I also conducted preliminary testing on a MacBook Air (8 GB RAM, Apple M2, macOS Tahoe 26.5.2), where I successfully compiled and ran both my HAT-trie NG and ART implementations. I did not attempt to compile or run the third-party ART implementations on macOS. However, the `print_mem()` function, which reports memory usage (including virtual memory size, VSZ), returns `-1` on macOS. I did not investigate or resolve this issue, as macOS is outside the scope of this project, and the intended use cases do not involve Apple Silicon hardware. The issue is likely related to platform-specific differences in the underlying system interfaces and could potentially be addressed through conditional compilation. Furthermore, I do not currently have access to Apple hardware with sufficient RAM to conduct meaningful large-scale performance and memory experiments. Consequently, no macOS benchmarking results are provided. Testing and evaluating the implementations on higher-memory Apple Silicon systems may be an interesting avenue for future work.

<br />

## 3. Results

Every results table lists: **Vsize** (MiB, lower is better), **Build** (s), **Search** (s), **Search ns/op** (search time per key in nanoseconds, i.e. search seconds x 10^9 divided by the number of keys in the search file) and **Bytes/key** (Vsize in bytes divided by the number of unique keys in the dataset, i.e. the memory used per key); lower is better for all of them. Times are averages over 2 runs, rounded to 2 decimal places (Vsize and Bytes/key are also shown to 2). A hyphen (-) means that the program aborted after running out of memory (RAM and swap), and "crashed" means that it aborted for another reason (explained in a note under the table). The **Self-delete** tables list the time in seconds to delete every key (lower is better). Unless noted, the HAT-trie NG rows are the default (SSE) build. The **Array Hash NG** rows (marked <sup>a</sup>) are included for perspective only (see 1.1): they are not like-for-like and are not part of the HAT-trie NG vs ART comparison or the summary in 3.0. They have no delete results.

### 3.0 Summary

Each ratio is **best ART / stock HAT-trie NG 512/8K**, taking the best ART for that metric (it can be a different implementation for each metric). The best ART is the best of ART (malloc), LibART, ARTSync, Blart and UnoDB (where UnoDB has a result); **ART (arena) is not included in the best ART** for Space, Build or Search. Instead, the **Build vs ART (arena)** column shows *ART (arena) build time / HAT-trie NG build time*. A value **above 1 means the HAT-trie NG is better**; below 1 means an ART is better (shown in bold); "~1x" means within 0.5% of 1. Tuned rows show the tuned HAT-trie NG against the same ARTs. The two **Delete** columns are different: they show *ART (arena) / HAT-trie NG* and *best freeing ART / HAT-trie NG* for the self-delete test (see 2.5). "Best freeing ART" is the fastest of ART (malloc), LibART, UnoDB and Blart, which free memory on delete like the HAT-trie NG. ART (arena) does not release memory on delete, and neither does ARTSync's key store, so those comparisons are not like-for-like (†); the same applies to the build time of ART (arena), whose allocator never releases memory. "—" means there was no data for that cell. All ratios are computed from the rounded values shown in the tables below (Vsize and times to 2 decimal places).

| Dataset | Avg key (bytes) | Space | Build | Search | Build vs ART (arena) † | Delete vs ART (arena) † | Delete vs best freeing ART |
|---|--:|--:|--:|--:|--:|--:|--:|
| 3.1 Distinct words (28.8M) | 9.6 | 1.79x | 1.37x | 1.85x | 1.18x | 1.23x | 1.52x |
| 3.2 Skewed words (752M) | 5.0 | 2.12x | 2.37x | 2.48x | 2.36x | 2.04x | 1.96x |
| 3.3 Index distinct, search skewed | 9.6 | 1.79x | 1.37x | 2.75x | 1.17x | 1.73x | 1.70x |
| 3.4 Genome | 9.0 | 1.61x | 2.31x | 2.47x | 2.64x | 2.56x | 2.44x |
| 3.5 URLs | 30.9 | 1.80x | 2.51x | 3.19x | 2.39x | 2.20x | 2.00x |
| 3.6 Sorted page titles, stock | 21.0 | 1.69x | **0.98x** | 1.70x | **0.84x** | 1.30x | 1.52x |
| 3.6 Sorted page titles, tuned 1.5K/8K | 21.0 | 1.04x | 1.16x | 2.12x | **0.99x** | 1.45x | 1.69x |
| 3.7 Sorted host names (reverse DNS), stock | 20.7 | 1.96x | **0.91x** | 1.82x | **0.78x** | 1.49x | 1.64x |
| 3.7 Sorted host names (reverse DNS), tuned 2K/8K | 20.7 | 1.05x | 1.12x | 2.32x | **0.96x** | 1.68x | 1.85x |
| 3.7.1 Partially sorted host names, stock | 20.7 | 1.74x | 1.05x | 1.52x | **0.90x** | 1.08x | 1.20x |
| 3.7.1 Partially sorted host names, tuned 1K/8K | 20.7 | 1.36x | 1.23x | 1.82x | 1.04x | 1.12x | 1.24x |
| 3.7.2 Unsorted host names | 20.7 | 1.74x | 1.57x | 2.17x | 1.38x | 1.55x | 1.66x |
| 3.8 Artificial (skewed) | 15.9 | 2.50x | 2.22x | 2.88x | 2.09x | 2.60x | 2.61x |
| 3.9 Login names (small, 0.7M) | 10.2 | 1.78x | ~1x | ~1x | **0.75x** | ~1x | 1.33x |
| 3.10 SHA512 keys (180M), stock | 128 | 1.09x | 1.14x | 1.11x | **0.83x** | **0.87x** | 1.14x |
| 3.10 SHA512 keys, tuned 4K/8K | 128 | 1.07x | 2.48x | 1.89x | 1.80x | 1.33x | 1.74x |
| 3.10.1 SHA512x32 keys (7M), stock | 4,096 | **0.95x** | **0.33x** | **0.77x** | **0.31x** | **0.48x** | **0.50x** |
| 3.10.1 SHA512x32 keys, tuned 6K/2K | 4,096 | ~1x | 1.29x | 1.35x | 1.23x | 1.12x | 1.17x |
| 3.11 Long file paths (20M), stock | 1,411 | **0.92x** | **0.25x** | **0.47x** | **0.24x** | **0.29x** | **0.31x** |
| 3.11 Long file paths, tuned 16K/8K | 1,411 | 1.01x | 1.13x | 1.11x | 1.09x | **0.88x** | **0.95x** |
| 3.11.1 Very long paths (5.4M), stock | 10,968 | **0.94x** | **0.08x** | **0.74x** | **0.08x** | **0.38x** | **0.40x** |
| 3.11.1 Very long paths, tuned 15K/2K | 10,968 | ~1x | **0.80x** | **0.94x** | **0.81x** | **0.88x** | **0.93x** |
| 3.12 Inodes (500M) | 10.9 | 2.79x | 1.79x | 1.56x | 1.37x | 1.51x | 1.90x |
| 3.13 MongoDB keys (600M) | 24 | 2.23x | 1.29x | 1.94x | 1.11x | 1.49x | 1.73x |
| 3.13 MongoDB keys (800M) | 24 | 2.23x | 1.36x | 2.09x | 1.14x | 1.50x | 3.61x |

3.9: this dataset is tiny (0.7M keys), so builds take only 0.03-0.06s and searches 0.01-0.03s. At 2 decimal places a difference of 0.01s moves a ratio by 25-50%, so treat the 3.9 ratios as coarse: the HAT-trie NG ties the best ART on build and search there.

The datasets (details and samples are in the sections below):

| # | Dataset | Keys | Unique | Size (MiB) | Key length min / max / avg |
|---|---|--:|--:|--:|---|
| 3.1 | Distinct words | 28,772,169 | all | 290.45 | 1 / 126 / 9.59 |
| 3.2 | Skewed words | 752,495,240 | 1,401,774 | 4,299.81 | 1 / 62 / 4.99 |
| 3.4 | Genome | 31,623,000 | 262,084 | 301.58 | 9 / 9 / 9.00 |
| 3.5 | URLs | 10,000,000 | 1,289,855 | 304.11 | 0 / 560 / 30.89 |
| 3.6 | Sorted page titles | 19,315,922 | all | 404.87 | 1 / 255 / 20.98 |
| 3.7 | Host names (3 orderings) | 29,452,143 | all | 609.06 | 4 / 253 / 20.68 |
| 3.8 | Artificial | 10,000,000 | 1,981,986 | 161.57 | 1 / 100 / 15.94 |
| 3.9 | Login names | 716,912 | all | 7.63 | 1 / 39 / 10.16 |
| 3.10 | SHA512 (hex) | 180,000,000 | all | 22,144.31 | 128 / 128 / 128.00 |
| 3.10.1 | SHA512x32 (hex) | 7,000,000 | all | 27,350.42 | 4,096 / 4,096 / 4,096.00 |
| 3.11 | Long file paths | 20,000,000 | all | 26,940.96 | 35 / 4,078 / 1,411.48 |
| 3.11.1 | Very long file paths | 5,400,000 | all | 56,487.14 | 36 / 32,748 / 10,967.72 |
| 3.12 | Inodes (emulating a FreeBSD ZFS NAS) | 500,000,000 | 498,738,397 | 5,678.70 | 10 / 11 / 10.91 |
| 3.13 | MongoDB primary keys | 800,000,000 (and 600,000,000) | all | 19,073.48 (800M) | 24 / 24 / 24.00 |

### 3.1-3.9 Words, text and host names

<details>
<summary><b>3.1 Distinct words</b> (28.8M keys, avg 9.6 bytes)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 814.76 | 3.71 | 2.12 | 73.79 | 29.69 |
| HAT-trie NG 1K/8K | 1,132.40 | 3.12 | 1.70 | 59.08 | 41.27 |
| ART (malloc) | 1,935.16 | 5.10 | 3.92 | 136.07 | 70.53 |
| ART (arena) | 1,603.10 | 4.37 | 3.90 | 135.62 | 58.42 |
| LibART | 2,089.42 | 5.97 | 4.45 | 154.52 | 76.15 |
| ARTSync | 1,460.20 | 6.36 | 4.39 | 152.72 | 53.22 |
| Blart | 3,278.28 | 7.75 | 4.73 | 164.26 | 119.47 |
| UnoDB | 2,461.62 | 6.18 | 5.48 | 190.53 | 89.71 |
| Array Hash NG 2048K<sup>a</sup> | 618.84 | 3.82 | 2.41 | 83.73 | 22.55 |
| Array Hash NG 4096K<sup>a</sup> | 664.43 | 3.04 | 1.73 | 60.09 | 24.21 |
| Array Hash NG 8192K<sup>a</sup> | 748.58 | 2.67 | 1.45 | 50.33 | 27.28 |
| Array Hash NG 12288K<sup>a</sup> | 811.26 | 2.40 | 1.34 | 46.54 | 29.57 |
| Array Hash NG 16384K<sup>a</sup> | 868.72 | 2.23 | 1.26 | 43.65 | 31.66 |
| Array Hash NG 20480K<sup>a</sup> | 917.35 | 2.12 | 1.19 | 41.36 | 33.43 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 4.12 |
| HAT-trie NG 1K/8K | 3.86 |
| ART (malloc) | 6.41 |
| ART (arena) † | 5.07 |
| LibART | 6.28 |
| ARTSync † | 6.41 |
| Blart | 7.13 |
| UnoDB | 7.39 |

Sample:

```text
IA001
http
www
193
114
248
```

</details>

<details>
<summary><b>3.2 Skewed words</b> (752M keys, only 1.4M unique, avg 5.0 bytes)</summary>

The index is built from, and searched with, this file (so most inserts are repeats).

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 46.47 | 12.94 | 12.09 | 16.07 | 34.76 |
| HAT-trie NG 1K/8K | 62.65 | 10.64 | 9.80 | 13.02 | 46.86 |
| ART (malloc) | 98.47 | 30.88 | 30.36 | 40.35 | 73.66 |
| ART (arena) | 131.52 | 30.55 | 30.13 | 40.03 | 98.38 |
| LibART | 107.84 | 35.91 | 33.34 | 44.30 | 80.67 |
| ARTSync | 124.57 | 30.72 | 29.97 | 39.83 | 93.18 |
| Blart | 170.60 | 52.53 | 38.72 | 51.45 | 127.61 |
| UnoDB | 127.06 | 33.70 | 31.99 | 42.51 | 95.05 |
| Array Hash NG 2048K<sup>a</sup> | 57.78 | 6.71 | 6.53 | 8.67 | 43.22 |
| Array Hash NG 4096K<sup>a</sup> | 75.90 | 6.73 | 6.54 | 8.69 | 56.78 |
| Array Hash NG 8192K<sup>a</sup> | 109.19 | 6.71 | 6.57 | 8.73 | 81.68 |
| Array Hash NG 12288K<sup>a</sup> | 141.73 | 6.74 | 6.58 | 8.74 | 106.02 |
| Array Hash NG 16384K<sup>a</sup> | 174.64 | 6.74 | 6.57 | 8.73 | 130.64 |
| Array Hash NG 20480K<sup>a</sup> | 206.74 | 6.75 | 6.58 | 8.74 | 154.65 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 12.52 |
| HAT-trie NG 1K/8K | 10.57 |
| ART (malloc) | 26.09 |
| ART (arena) † | 25.59 |
| LibART | 24.53 |
| ARTSync †‡ | 26.41 |
| Blart | 30.84 |
| UnoDB | 34.37 |

‡ ARTSync reported 4,943 fewer keys deleted than were inserted (1,396,831 of 1,401,774). See 4.5.

Sample:

```text
AP
r
a
PM
APArts
PM
```

</details>

<details>
<summary><b>3.3 Index the distinct words (3.1), search with the skewed words (3.2)</b></summary>

The index holds 28.8M distinct words; the search file has 752M words, of which only 1.4M are unique (and not all are found). This is the access pattern a cache sees in practice.

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 814.15 | 3.73 | 13.30 | 17.68 | 29.67 |
| HAT-trie NG 1K/8K | 1,132.24 | 3.24 | 11.51 | 15.29 | 41.26 |
| ART (malloc) | 1,934.77 | 5.10 | 36.65 | 48.70 | 70.51 |
| ART (arena) | 1,603.04 | 4.38 | 36.81 | 48.91 | 58.42 |
| LibART | 2,089.70 | 5.97 | 38.95 | 51.77 | 76.16 |
| ARTSync | 1,460.89 | 6.36 | 36.57 | 48.60 | 53.24 |
| Blart | 3,278.40 | 7.75 | 40.93 | 54.39 | 119.48 |
| UnoDB | 2,462.17 | 6.17 | 38.47 | 51.12 | 89.73 |
| Array Hash NG 2048K<sup>a</sup> | 618.01 | 3.79 | 7.29 | 9.69 | 22.52 |
| Array Hash NG 4096K<sup>a</sup> | 664.27 | 3.04 | 7.24 | 9.62 | 24.21 |
| Array Hash NG 8192K<sup>a</sup> | 748.13 | 2.68 | 7.22 | 9.59 | 27.26 |
| Array Hash NG 12288K<sup>a</sup> | 811.61 | 2.40 | 7.18 | 9.54 | 29.58 |
| Array Hash NG 16384K<sup>a</sup> | 868.99 | 2.23 | 7.13 | 9.48 | 31.67 |
| Array Hash NG 20480K<sup>a</sup> | 916.06 | 2.11 | 7.11 | 9.45 | 33.38 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete variant** (index built from the distinct words, then deleted using the skewed file: 752M delete requests, of which 995,016 keys exist in the index; seconds, † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 20.27 |
| HAT-trie NG 1K/8K | 16.63 |
| ART (malloc) | 35.30 |
| ART (arena) † | 35.07 |
| LibART | 34.40 |
| ARTSync † | crashed |
| Blart | 38.69 |
| UnoDB | 43.30 |

ARTSync crashed in this test (in both runs, killed by SIGABRT) with a heap-corruption error (`corrupted size vs. prev_size while consolidating`), which is probably linked to the delete bug described in 4.5.

</details>

<details>
<summary><b>3.4 Genome</b> (31.6M keys, 262K unique, 9 bytes each)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 10.83 | 0.99 | 0.80 | 25.23 | 43.33 |
| HAT-trie NG 1K/8K | 11.69 | 0.81 | 0.69 | 21.66 | 46.77 |
| ART (malloc) | 17.48 | 2.71 | 2.73 | 86.20 | 69.94 |
| ART (arena) | 67.36 | 2.61 | 2.83 | 89.56 | 269.50 |
| LibART | 21.18 | 2.96 | 2.81 | 88.76 | 84.74 |
| ARTSync | 80.49 | 2.46 | 2.45 | 77.54 | 322.03 |
| Blart | 33.03 | 3.54 | 2.86 | 90.35 | 132.15 |
| UnoDB | 29.39 | 2.29 | 1.98 | 62.49 | 117.59 |
| Array Hash NG 2048K<sup>a</sup> | 27.75 | 0.25 | 0.26 | 8.25 | 111.03 |
| Array Hash NG 4096K<sup>a</sup> | 44.06 | 0.26 | 0.29 | 9.01 | 176.28 |
| Array Hash NG 8192K<sup>a</sup> | 75.75 | 0.30 | 0.32 | 10.25 | 303.07 |
| Array Hash NG 12288K<sup>a</sup> | 107.00 | 0.29 | 0.36 | 11.45 | 428.10 |
| Array Hash NG 16384K<sup>a</sup> | 139.35 | 0.30 | 0.37 | 11.76 | 557.53 |
| Array Hash NG 20480K<sup>a</sup> | 171.82 | 0.29 | 0.34 | 10.88 | 687.44 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 0.16 |
| HAT-trie NG 1K/8K | 0.15 |
| ART (malloc) | 0.41 |
| ART (arena) † | 0.41 |
| LibART | 0.39 |
| ARTSync † | 0.40 |
| Blart | 0.41 |
| UnoDB | 0.43 |

(ART (arena)'s vsize is inflated by its 64 MiB blocks on a dataset this small.)

Sample:

```text
ccacggacc
gactggcca
ggattgaaa
tgtttattg
ttggtgaag
```

</details>

<details>
<summary><b>3.5 URLs</b> (10M keys, 1.3M unique, avg 30.9 bytes)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 69.22 | 0.51 | 0.42 | 41.90 | 56.27 |
| HAT-trie NG 1K/8K | 82.29 | 0.44 | 0.36 | 36.00 | 66.90 |
| ART (malloc) | 131.85 | 1.28 | 1.34 | 134.00 | 107.19 |
| ART (arena) | 131.40 | 1.22 | 1.31 | 131.00 | 106.82 |
| LibART | 136.15 | 1.42 | 1.45 | 145.30 | 110.68 |
| ARTSync | 124.73 | 1.44 | 1.43 | 143.40 | 101.40 |
| Blart | 186.83 | 2.00 | 1.70 | 169.50 | 151.88 |
| UnoDB | 195.46 | 1.64 | 1.73 | 172.80 | 158.90 |
| Array Hash NG 2048K<sup>a</sup> | 88.73 | 0.23 | 0.20 | 20.10 | 72.13 |
| Array Hash NG 4096K<sup>a</sup> | 108.19 | 0.24 | 0.21 | 20.80 | 87.95 |
| Array Hash NG 8192K<sup>a</sup> | 140.74 | 0.26 | 0.21 | 21.30 | 114.41 |
| Array Hash NG 12288K<sup>a</sup> | 173.74 | 0.26 | 0.21 | 21.30 | 141.24 |
| Array Hash NG 16384K<sup>a</sup> | 205.96 | 0.26 | 0.21 | 21.40 | 167.43 |
| Array Hash NG 20480K<sup>a</sup> | 237.55 | 0.27 | 0.21 | 21.40 | 193.11 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 0.50 |
| HAT-trie NG 1K/8K | 0.45 |
| ART (malloc) | 1.15 |
| ART (arena) † | 1.10 |
| LibART | 1.00 |
| ARTSync †‡ | 1.12 |
| Blart | 1.26 |
| UnoDB | 1.30 |

‡ ARTSync reported 4,287 fewer keys deleted than were inserted (1,285,568 of 1,289,855). See 4.5.

Sample (illustrative, in the same form as the data):

```text
www.example-college.edu/forums/test/7.html
www1.example-media.net
www.example-travel.co.uk/
mail.example.com/app/add
www.example-weather.com
```

</details>

<details>
<summary><b>3.6 Sorted page titles</b> (19.3M distinct keys, avg 21.0 bytes)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 787.23 | 1.25 | 0.50 | 25.73 | 42.74 |
| HAT-trie NG 1K/8K | 1,039.88 | 1.11 | 0.43 | 22.31 | 56.45 |
| HAT-trie NG 1.5K/8K | 1,277.93 | 1.06 | 0.40 | 20.92 | 69.37 |
| ART (malloc) | 1,665.88 | 1.23 | 0.85 | 44.16 | 90.43 |
| ART (arena) | 1,411.44 | 1.05 | 0.84 | 43.64 | 76.62 |
| LibART | 1,738.72 | 1.31 | 0.87 | 45.25 | 94.39 |
| ARTSync | 1,333.28 | 1.91 | 1.10 | 56.74 | 72.38 |
| Blart | 2,478.43 | 1.81 | 0.89 | 45.87 | 134.54 |
| UnoDB | 2,441.92 | 1.63 | 1.23 | 63.73 | 132.56 |
| Array Hash NG 2048K<sup>a</sup> | 659.05 | 2.37 | 1.38 | 71.50 | 35.78 |
| Array Hash NG 4096K<sup>a</sup> | 702.83 | 1.96 | 1.11 | 57.57 | 38.15 |
| Array Hash NG 8192K<sup>a</sup> | 765.04 | 1.68 | 0.97 | 50.22 | 41.53 |
| Array Hash NG 12288K<sup>a</sup> | 816.74 | 1.53 | 0.90 | 46.75 | 44.34 |
| Array Hash NG 16384K<sup>a</sup> | 864.24 | 1.42 | 0.84 | 43.59 | 46.92 |
| Array Hash NG 20480K<sup>a</sup> | 912.78 | 1.34 | 0.80 | 41.31 | 49.55 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 0.79 |
| HAT-trie NG 1K/8K | 0.73 |
| HAT-trie NG 1.5K/8K | 0.71 |
| ART (malloc) | 1.31 |
| ART (arena) † | 1.03 |
| LibART | 1.20 |
| ARTSync † | 1.92 |
| Blart | 1.42 |
| UnoDB | 1.90 |

Sample (illustrative, in the same form as the data):

```text
"Autumn"_Leaves_Festival
"Autumn_Garden_Society"
"Dr._Ana/Ben"
"Harbour"_Lights_Festival
"Harbour_Lights_Festival"
```

</details>

<details>
<summary><b>3.7 Sorted host names in reverse-DNS form</b> (29.5M distinct keys, avg 20.7 bytes)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 1,003.82 | 2.05 | 0.80 | 27.03 | 35.74 |
| HAT-trie NG 1K/8K | 1,312.00 | 1.82 | 0.69 | 23.50 | 46.71 |
| HAT-trie NG 2K/8K | 1,873.95 | 1.66 | 0.63 | 21.39 | 66.72 |
| ART (malloc) | 2,522.92 | 1.86 | 1.47 | 49.91 | 89.82 |
| ART (arena) | 2,051.42 | 1.59 | 1.46 | 49.64 | 73.04 |
| LibART | 2,621.76 | 1.95 | 1.49 | 50.59 | 93.34 |
| ARTSync | 1,969.46 | 2.88 | 1.62 | 54.97 | 70.12 |
| Blart | 3,719.28 | 2.73 | 1.46 | 49.47 | 132.42 |
| UnoDB | 3,141.36 | 2.41 | 1.96 | 66.62 | 111.84 |
| Array Hash NG 2048K<sup>a</sup> | 971.20 | 4.75 | 2.86 | 97.07 | 34.58 |
| Array Hash NG 4096K<sup>a</sup> | 1,014.84 | 3.49 | 1.97 | 66.82 | 36.13 |
| Array Hash NG 8192K<sup>a</sup> | 1,094.32 | 2.94 | 1.60 | 54.29 | 38.96 |
| Array Hash NG 12288K<sup>a</sup> | 1,151.71 | 2.64 | 1.48 | 50.12 | 41.00 |
| Array Hash NG 16384K<sup>a</sup> | 1,215.88 | 2.43 | 1.40 | 47.40 | 43.29 |
| Array Hash NG 20480K<sup>a</sup> | 1,264.98 | 2.29 | 1.33 | 45.06 | 45.04 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 1.21 |
| HAT-trie NG 1K/8K | 1.12 |
| HAT-trie NG 2K/8K | 1.07 |
| ART (malloc) | 2.21 |
| ART (arena) † | 1.80 |
| LibART | 1.98 |
| ARTSync † | 2.96 |
| Blart | 2.12 |
| UnoDB | 2.89 |

Sample (illustrative host names in the same form as the data):

```text
com.acme-tools
com.acme-tools.www
com.bluebird-books
com.bluebird-books.shop
com.cedar-valley
com.cedar-valley.www
```

</details>

<details>
<summary><b>3.7.1 Partially sorted host names</b> (same hosts converted to forward-DNS form)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 1,086.47 | 2.93 | 1.68 | 56.91 | 38.68 |
| HAT-trie NG 1K/8K | 1,385.76 | 2.52 | 1.40 | 47.36 | 49.34 |
| HAT-trie NG 2K/8K | 1,930.29 | 2.32 | 1.26 | 42.71 | 68.72 |
| ART (malloc) | 2,441.16 | 3.09 | 2.55 | 86.62 | 86.91 |
| ART (arena) | 1,987.25 | 2.63 | 2.51 | 85.26 | 70.75 |
| LibART | 2,541.08 | 3.31 | 2.67 | 90.55 | 90.47 |
| ARTSync | 1,887.52 | 4.13 | 2.98 | 101.11 | 67.20 |
| Blart | 3,605.39 | 4.46 | 2.99 | 101.59 | 128.36 |
| UnoDB | 4,287.81 | 4.19 | 3.93 | 133.54 | 152.66 |
| Array Hash NG 2048K<sup>a</sup> | 971.25 | 4.71 | 2.84 | 96.33 | 34.58 |
| Array Hash NG 4096K<sup>a</sup> | 1,015.21 | 3.48 | 1.95 | 66.31 | 36.14 |
| Array Hash NG 8192K<sup>a</sup> | 1,094.19 | 2.94 | 1.60 | 54.33 | 38.96 |
| Array Hash NG 12288K<sup>a</sup> | 1,151.83 | 2.64 | 1.48 | 50.12 | 41.01 |
| Array Hash NG 16384K<sup>a</sup> | 1,215.83 | 2.43 | 1.40 | 47.36 | 43.29 |
| Array Hash NG 20480K<sup>a</sup> | 1,265.94 | 2.29 | 1.33 | 45.12 | 45.07 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 3.01 |
| HAT-trie NG 1K/8K | 2.90 |
| HAT-trie NG 2K/8K | 2.78 |
| ART (malloc) | 4.08 |
| ART (arena) † | 3.26 |
| LibART | 3.60 |
| ARTSync † | 4.41 |
| Blart | 4.37 |
| UnoDB | 5.27 |

Sample (illustrative host names in the same form as the data):

```text
acme-tools.com
www.acme-tools.com
bluebird-books.com
shop.bluebird-books.com
cedar-valley.com
www.cedar-valley.com
```

</details>

<details>
<summary><b>3.7.2 Unsorted host names</b> (forward-DNS form, shuffled)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 1,085.65 | 5.44 | 3.06 | 103.86 | 38.65 |
| HAT-trie NG 1K/8K | 1,382.73 | 4.40 | 2.31 | 78.36 | 49.23 |
| ART (malloc) | 2,440.94 | 8.54 | 6.64 | 225.38 | 86.90 |
| ART (arena) | 1,988.04 | 7.49 | 6.62 | 224.91 | 70.78 |
| LibART | 2,540.66 | 9.58 | 7.19 | 243.96 | 90.45 |
| ARTSync | 1,887.35 | 10.61 | 8.82 | 299.47 | 67.19 |
| Blart | 3,605.34 | 11.90 | 7.88 | 267.55 | 128.36 |
| UnoDB | 4,289.60 | 10.71 | 10.07 | 341.77 | 152.72 |
| Array Hash NG 2048K<sup>a</sup> | 973.89 | 4.66 | 2.88 | 97.92 | 34.67 |
| Array Hash NG 4096K<sup>a</sup> | 1,018.04 | 3.49 | 1.98 | 67.16 | 36.24 |
| Array Hash NG 8192K<sup>a</sup> | 1,099.19 | 2.95 | 1.62 | 55.14 | 39.13 |
| Array Hash NG 12288K<sup>a</sup> | 1,159.49 | 2.64 | 1.49 | 50.62 | 41.28 |
| Array Hash NG 16384K<sup>a</sup> | 1,216.58 | 2.42 | 1.41 | 47.98 | 43.31 |
| Array Hash NG 20480K<sup>a</sup> | 1,263.82 | 2.28 | 1.34 | 45.60 | 45.00 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 5.64 |
| HAT-trie NG 1K/8K | 5.04 |
| ART (malloc) | 10.26 |
| ART (arena) † | 8.77 |
| LibART | 9.34 |
| ARTSync † | 10.43 |
| Blart | 10.64 |
| UnoDB | 12.31 |

Sample (illustrative host names in the same form as the data):

```text
shop.bluebird-books.com
cedar-valley.com
www.maple-street.org
acme-tools.com
harbor-lights.co.uk
www.cedar-valley.com
```

</details>

<details>
<summary><b>3.8 Artificially generated data</b> (10M keys, 2.0M unique, skewed distribution)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 87.36 | 0.67 | 0.48 | 47.70 | 46.22 |
| HAT-trie NG 1K/8K | 100.00 | 0.61 | 0.43 | 42.60 | 52.91 |
| ART (malloc) | 218.07 | 1.49 | 1.57 | 156.60 | 115.37 |
| ART (arena) | 194.85 | 1.40 | 1.54 | 154.00 | 103.09 |
| LibART | 225.57 | 1.53 | 1.73 | 172.80 | 119.34 |
| ARTSync | 229.01 | 1.55 | 1.38 | 137.70 | 121.16 |
| Blart | 309.40 | 1.83 | 1.61 | 160.70 | 163.69 |
| UnoDB | 289.31 | 1.56 | 1.59 | 158.50 | 153.06 |
| Array Hash NG 2048K<sup>a</sup> | 129.21 | 0.25 | 0.21 | 21.10 | 68.36 |
| Array Hash NG 4096K<sup>a</sup> | 149.12 | 0.25 | 0.21 | 20.60 | 78.89 |
| Array Hash NG 8192K<sup>a</sup> | 184.41 | 0.25 | 0.20 | 20.00 | 97.56 |
| Array Hash NG 12288K<sup>a</sup> | 217.96 | 0.26 | 0.20 | 19.60 | 115.31 |
| Array Hash NG 16384K<sup>a</sup> | 250.54 | 0.25 | 0.19 | 19.40 | 132.55 |
| Array Hash NG 20480K<sup>a</sup> | 282.85 | 0.26 | 0.19 | 19.20 | 149.64 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 0.57 |
| HAT-trie NG 1K/8K | 0.52 |
| ART (malloc) | 1.59 |
| ART (arena) † | 1.48 |
| LibART | 1.49 |
| ARTSync †‡ | 1.58 |
| Blart | 1.60 |
| UnoDB | 1.68 |

‡ ARTSync reported 503 fewer keys deleted than were inserted (1,981,483 of 1,981,986). See 4.5.

Sample:

```text
aaaaaaaaaaaaaaaaaaaaaabaaaaaaaaa
aaaaaaaaba
aaaaaaaaaaaaaaaaabaaaabaaa
baabaaaaaa
aaaaaa
```

</details>

<details>
<summary><b>3.9 A small distinct dataset: login names</b> (0.7M keys, avg 10.2 bytes)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 29.28 | 0.04 | 0.02 | 22.32 | 42.83 |
| HAT-trie NG 1K/8K | 39.88 | 0.03 | 0.01 | 18.13 | 58.33 |
| ART (malloc) | 52.22 | 0.04 | 0.02 | 26.50 | 76.38 |
| ART (arena) | 67.13 | 0.03 | 0.02 | 25.11 | 98.19 |
| LibART | 57.57 | 0.04 | 0.02 | 26.50 | 84.20 |
| ARTSync | 98.38 | 0.05 | 0.03 | 37.66 | 143.89 |
| Blart | 87.41 | 0.06 | 0.02 | 32.08 | 127.85 |
| UnoDB | 79.34 | 0.04 | 0.03 | 39.06 | 116.04 |
| Array Hash NG 2048K<sup>a</sup> | 41.48 | 0.02 | 0.01 | 16.74 | 60.67 |
| Array Hash NG 4096K<sup>a</sup> | 58.50 | 0.03 | 0.01 | 18.13 | 85.56 |
| Array Hash NG 8192K<sup>a</sup> | 90.94 | 0.03 | 0.01 | 19.53 | 133.01 |
| Array Hash NG 12288K<sup>a</sup> | 122.71 | 0.03 | 0.01 | 19.53 | 179.48 |
| Array Hash NG 16384K<sup>a</sup> | 153.65 | 0.04 | 0.01 | 19.53 | 224.73 |
| Array Hash NG 20480K<sup>a</sup> | 185.64 | 0.04 | 0.01 | 18.13 | 271.52 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 0.03 |
| HAT-trie NG 1K/8K | 0.02 |
| ART (malloc) | 0.04 |
| ART (arena) † | 0.03 |
| LibART | 0.04 |
| ARTSync † | 0.05 |
| Blart | 0.05 |
| UnoDB | 0.05 |

Sample (illustrative, in the same form as the data):

```text
0000000100000000
00000user
0000alpha
0000sample
0000user99
```

</details>

### 3.10-3.11 Long keys

<details>
<summary><b>3.10 SHA512 keys</b> (180M distinct 128-character hex keys)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 26,380.50 | 46.33 | 25.03 | 139.06 | 153.68 |
| HAT-trie NG 1K/8K | 25,961.39 | 36.15 | 19.89 | 110.50 | 151.24 |
| HAT-trie NG 2K/8K | 25,950.91 | 27.76 | 17.07 | 94.83 | 151.18 |
| HAT-trie NG 3K/8K | 26,406.88 | 23.42 | 15.71 | 87.28 | 153.83 |
| HAT-trie NG 4K/8K | 27,006.37 | 21.31 | 14.74 | 81.88 | 157.32 |
| ART (malloc) | 32,889.80 | 52.88 | 27.89 | 154.96 | 191.60 |
| ART (arena) | 29,571.36 | 38.45 | 28.14 | 156.32 | 172.27 |
| LibART | 32,889.46 | 54.93 | 28.52 | 158.47 | 191.59 |
| ARTSync | 28,792.10 | 53.91 | 47.00 | 261.12 | 167.73 |
| Blart | 39,017.27 | 77.01 | 59.21 | 328.92 | 227.29 |
| UnoDB | - | - | - | - | - |
| Array Hash NG 2048K<sup>a</sup> | 24,321.08 | 115.14 | 87.76 | 487.56 | 141.68 |
| Array Hash NG 4096K<sup>a</sup> | 24,539.15 | 79.08 | 62.15 | 345.28 | 142.95 |
| Array Hash NG 8192K<sup>a</sup> | 24,889.42 | 59.09 | 45.21 | 251.14 | 144.99 |
| Array Hash NG 12288K<sup>a</sup> | 25,151.75 | 51.45 | 39.48 | 219.35 | 146.52 |
| Array Hash NG 16384K<sup>a</sup> | 25,612.61 | 46.81 | 35.59 | 197.72 | 149.20 |
| Array Hash NG 20480K<sup>a</sup> | 26,589.29 | 43.41 | 32.54 | 180.80 | 154.89 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 46.41 |
| HAT-trie NG 1K/8K | 41.02 |
| HAT-trie NG 2K/8K | 36.07 |
| HAT-trie NG 3K/8K | 32.63 |
| HAT-trie NG 4K/8K | 30.31 |
| ART (malloc) | 55.23 |
| ART (arena) † | 40.21 |
| LibART | 52.68 |
| ARTSync † | 51.81 |
| Blart | 71.15 |
| UnoDB | - |

Sample:

```text
68454ae523291136b14598e22c4192468b359f30177524e6ae6fd7694e469af398919b1a6f29cbbc10f1fab4ad4cf02032645144e71c63b1ad1dc4cf5e67177e
5704cb1c9dd4409ce4581279829875c5578a6a9d23cc51e8ff3d90eb7c3797d181204a59c5ee90eddfbdb9465566e5f0e1beaf75b40c6a5b2afd8bd1a0cc3257
```

</details>

<details>
<summary><b>3.10.1 SHA512x32 keys</b> (7M distinct 4096-character hex keys)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 29,175.61 | 11.08 | 3.67 | 524.71 | 4,370.41 |
| HAT-trie NG 1K/8K | 29,136.87 | 7.28 | 3.38 | 483.14 | 4,364.60 |
| HAT-trie NG 2K/8K | 28,452.70 | 5.16 | 2.59 | 369.29 | 4,262.12 |
| HAT-trie NG 4K/8K | 28,142.10 | 4.09 | 2.30 | 328.71 | 4,215.59 |
| HAT-trie NG 4K/2K | 27,663.27 | 2.97 | 2.22 | 316.86 | 4,143.86 |
| HAT-trie NG 4K/2K (AVX2) | 27,663.27 | 2.95 | 2.13 | 304.00 | 4,143.86 |
| HAT-trie NG 6K/2K | 27,680.48 | 2.82 | 2.10 | 299.57 | 4,146.44 |
| HAT-trie NG 6K/2K (AVX2) | 27,681.11 | 2.76 | 2.01 | 286.43 | 4,146.54 |
| ART (malloc) | 27,781.95 | 3.64 | 2.84 | 405.71 | 4,161.64 |
| ART (arena) | 27,715.34 | 3.48 | 2.87 | 409.43 | 4,151.66 |
| LibART | 27,782.11 | 3.87 | 2.86 | 408.43 | 4,161.66 |
| ARTSync | 27,690.09 | 4.41 | 2.98 | 426.14 | 4,147.88 |
| Blart | 28,020.29 | 4.37 | 3.28 | 468.00 | 4,197.34 |
| UnoDB | - | - | - | - | - |
| Array Hash NG 2048K<sup>a</sup> | 29,027.43 | 5.79 | 3.58 | 510.71 | 4,348.21 |
| Array Hash NG 4096K<sup>a</sup> | 28,606.02 | 4.21 | 3.10 | 443.00 | 4,285.08 |
| Array Hash NG 8192K<sup>a</sup> | 28,350.76 | 3.29 | 2.48 | 354.57 | 4,246.85 |
| Array Hash NG 12288K<sup>a</sup> | 28,207.90 | 3.01 | 2.30 | 329.00 | 4,225.45 |
| Array Hash NG 16384K<sup>a</sup> | 28,081.66 | 2.82 | 2.20 | 314.29 | 4,206.54 |
| Array Hash NG 20480K<sup>a</sup> | 28,005.38 | 2.69 | 2.13 | 304.43 | 4,195.11 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 6.16 |
| HAT-trie NG 1K/8K | 5.07 |
| HAT-trie NG 2K/8K | 3.53 |
| HAT-trie NG 4K/8K | 3.08 |
| HAT-trie NG 4K/2K | 2.88 |
| HAT-trie NG 4K/2K (AVX2) | 2.75 |
| HAT-trie NG 6K/2K | 2.63 |
| HAT-trie NG 6K/2K (AVX2) | 2.50 |
| ART (malloc) | 3.36 |
| ART (arena) † | 2.95 |
| LibART | 3.09 |
| ARTSync † | 3.40 |
| Blart | 3.62 |
| UnoDB | - |

Sample (each key is 4096 bytes long and is shortened here):

```text
68454ae523291136b14598e22c4192468b359f30177524e6ae6fd7694e469af398919b1a6f29cbbc10f1fab4ad4cf02032645144e71c63b1ad1dc4cf5e67177e...[4096 chars long]
5704cb1c9dd4409ce4581279829875c5578a6a9d23cc51e8ff3d90eb7c3797d181204a59c5ee90eddfbdb9465566e5f0e1beaf75b40c6a5b2afd8bd1a0cc3257...[4096 chars long]
```

</details>

<details>
<summary><b>3.11 Long file paths</b> (20M distinct keys, avg 1,411 bytes, max 4,078)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 30,157.96 | 30.31 | 10.28 | 513.85 | 1,581.15 |
| HAT-trie NG 1K/8K | 28,651.58 | 17.40 | 8.46 | 422.95 | 1,502.17 |
| HAT-trie NG 8K/8K | 27,249.88 | 7.44 | 4.77 | 238.55 | 1,428.68 |
| HAT-trie NG 16K/8K | 27,641.44 | 6.68 | 4.38 | 219.15 | 1,449.21 |
| ART (malloc) | 28,084.73 | 7.52 | 5.29 | 264.65 | 1,472.45 |
| ART (arena) | 27,843.67 | 7.27 | 5.31 | 265.60 | 1,459.81 |
| LibART | 28,241.47 | 8.51 | 5.75 | 287.25 | 1,480.67 |
| ARTSync | 27,802.19 | 9.89 | 4.86 | 242.85 | 1,457.64 |
| Blart | 28,953.18 | 8.89 | 6.39 | 319.45 | 1,517.98 |
| UnoDB | - | - | - | - | - |
| Array Hash NG 2048K<sup>a</sup> | 28,549.67 | 16.09 | 7.36 | 367.85 | 1,496.82 |
| Array Hash NG 4096K<sup>a</sup> | 29,307.61 | 10.37 | 5.59 | 279.35 | 1,536.56 |
| Array Hash NG 8192K<sup>a</sup> | 29,543.32 | 7.12 | 4.22 | 210.80 | 1,548.92 |
| Array Hash NG 12288K<sup>a</sup> | 28,764.89 | 5.83 | 3.94 | 196.85 | 1,508.11 |
| Array Hash NG 16384K<sup>a</sup> | 28,014.81 | 5.14 | 3.76 | 187.75 | 1,468.78 |
| Array Hash NG 20480K<sup>a</sup> | 27,723.79 | 4.72 | 3.61 | 180.65 | 1,453.53 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 19.44 |
| HAT-trie NG 1K/8K | 14.16 |
| HAT-trie NG 8K/8K | 7.08 |
| HAT-trie NG 16K/8K | 6.40 |
| ART (malloc) | 6.36 |
| ART (arena) † | 5.65 |
| LibART | 6.09 |
| ARTSync † | 6.66 |
| Blart | 6.70 |
| UnoDB | - |

</details>

<details>
<summary><b>3.11.1 Very long file paths</b> (5.4M distinct keys, avg ~10,968 bytes, max 32,748)</summary>

This is a stress test. Keys this long are not practical for file paths (Linux caps them at 4096), but I wanted data on how the HAT-trie NG behaves under extreme conditions, which as far as I know has not been tested before. The dataset is relatively small in number (5.4M keys) but large in space (56,487.14 MiB). AVX2 gives the HAT-trie NG a small search advantage on keys this long (about 3-4% here), so both SSE and AVX2 builds are shown.

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 60,353.13 | 68.01 | 4.37 | 809.81 | 11,719.42 |
| HAT-trie NG 512/8K (AVX2) | 60,357.08 | 68.20 | 4.25 | 786.11 | 11,720.18 |
| HAT-trie NG 15K/2K | 56,869.63 | 6.90 | 3.44 | 636.85 | 11,042.99 |
| HAT-trie NG 15K/2K (AVX2) | 56,868.58 | 6.88 | 3.31 | 612.78 | 11,042.78 |
| ART (malloc) | 56,807.65 | 5.55 | 3.24 | 600.74 | 11,030.95 |
| ART (arena) | 56,772.25 | 5.58 | 3.26 | 603.89 | 11,024.08 |
| LibART | 56,843.84 | 6.31 | 3.38 | 625.93 | 11,037.98 |
| ARTSync | 56,775.29 | 8.97 | 4.47 | 826.85 | 11,024.67 |
| Blart | 57,037.10 | 5.87 | 3.53 | 652.96 | 11,075.51 |
| UnoDB | - | - | - | - | - |
| Array Hash NG 2048K<sup>a</sup> | 62,382.85 | 11.61 | 6.25 | 1158.15 | 12,113.55 |
| Array Hash NG 4096K<sup>a</sup> | 59,083.43 | 8.01 | 3.43 | 634.26 | 11,472.86 |
| Array Hash NG 8192K<sup>a</sup> | 57,254.37 | 6.28 | 3.08 | 571.11 | 11,117.70 |
| Array Hash NG 12288K<sup>a</sup> | 56,905.90 | 5.93 | 2.99 | 554.07 | 11,050.03 |
| Array Hash NG 16384K<sup>a</sup> | 56,804.49 | 5.63 | 2.90 | 536.30 | 11,030.34 |
| Array Hash NG 20480K<sup>a</sup> | 56,779.86 | 5.34 | 2.86 | 529.44 | 11,025.56 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 8.98 |
| HAT-trie NG 512/8K (AVX2) | 8.86 |
| HAT-trie NG 1K/8K | 6.78 |
| HAT-trie NG 15K/2K | 3.89 |
| HAT-trie NG 15K/2K (AVX2) | 3.75 |
| ART (malloc) | 3.65 |
| ART (arena) † | 3.41 |
| LibART | 3.63 |
| ARTSync † | 4.95 |
| Blart | 3.76 |
| UnoDB | - |

Sample (some keys run to thousands of bytes; one is truncated here):

```text
/zpool0/homedir/user_1/projects/app_1/docs/document_export_1_sub_sub_sub_sub_sub_sub_sub_sub_sub_sub_final.pdf
/var/log/zfs_audit/www_%Y%m%d_2.log
/tank/data/dataset_3/jail_8895/archive_4902/backup_2593/nodes_3838/ ... [~4,000 more bytes] ... .tar.zst
```

<details>
<summary>All tuning runs (slots/capacity)</summary>

| HAT-trie NG | Vsize (MiB) | Build SSE (s) | Build AVX2 (s) | Search SSE (s) | Search SSE ns/op | Search AVX2 (s) | Search AVX2 ns/op | Bytes/key | Delete SSE (s) | Delete AVX2 (s) |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 512/8K (stock) | 60,353.13 | 68.01 | 68.20 | 4.37 | 809.81 | 4.25 | 786.11 | 11,719.42 | 8.98 | 8.86 |
| 1K/8K | 60,041.25 | 39.61 | 39.59 | 4.18 | 773.15 | 4.01 | 742.78 | 11,658.85 | 6.78 | 6.63 |
| 12K/2K | 56,850.57 | 7.23 | 7.18 | 3.46 | 639.81 | 3.32 | 615.56 | 11,039.29 | 3.97 | 3.82 |
| 13K/2K | 56,852.23 | 7.01 | 6.96 | 3.45 | 638.89 | 3.32 | 614.63 | 11,039.61 | 3.93 | 3.78 |
| 14K/2K | 56,855.57 | 6.93 | 6.90 | 3.44 | 637.22 | 3.31 | 613.52 | 11,040.26 | 3.91 | 3.78 |
| 15K/2K (tuned) | 56,869.63 | 6.90 | 6.88 | 3.44 | 636.85 | 3.31 | 612.78 | 11,042.99 | 3.89 | 3.75 |
| 16K/2K | 56,895.09 | 6.89 | 6.87 | 3.44 | 636.30 | 3.30 | 611.85 | 11,047.93 | 3.88 | 3.73 |

15K/2K is the tuned setting used elsewhere in this README: between 12K and 16K slots, build, search and delete times flatten out while Vsize rises only slightly (15K/2K adds ~19 MiB over 12K/2K and is within 0.3% of the fastest times). The Bytes/key column is for the SSE build.

</details>

</details>

### 3.12-3.13 Large key counts

<details>
<summary><b>3.12 Inodes</b> (500M keys, 498.7M unique, 10-11 digits, emulating a FreeBSD ZFS NAS)</summary>

The keys were generated randomly, so a few duplicates occurred (it is difficult to generate 500M unique keys without keeping track of all of them); 498.7M of the 500M are unique.

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 8,957.08 | 96.67 | 63.10 | 126.20 | 18.83 |
| HAT-trie NG 1K/8K | 10,359.91 | 81.72 | 45.54 | 91.09 | 21.78 |
| ART (malloc) | 32,550.11 | 172.82 | 98.32 | 196.64 | 68.44 |
| ART (arena) | 26,882.80 | 132.16 | 99.12 | 198.23 | 56.52 |
| LibART | 40,160.51 | 181.59 | 101.71 | 203.42 | 84.44 |
| ARTSync | 24,952.55 | 177.60 | 119.05 | 238.10 | 52.46 |
| Blart | 57,651.89 | 243.27 | 198.54 | 397.07 | 121.21 |
| UnoDB | 47,637.64 | 184.04 | 174.79 | 349.57 | 100.16 |
| Array Hash NG 2048K<sup>a</sup> | 9,691.14 | 255.64 | 200.60 | 401.19 | 20.38 |
| Array Hash NG 4096K<sup>a</sup> | 9,781.11 | 177.75 | 146.11 | 292.21 | 20.56 |
| Array Hash NG 8192K<sup>a</sup> | 10,297.11 | 134.25 | 115.43 | 230.86 | 21.65 |
| Array Hash NG 12288K<sup>a</sup> | 10,999.73 | 116.61 | 100.92 | 201.84 | 23.13 |
| Array Hash NG 16384K<sup>a</sup> | 11,054.25 | 107.32 | 90.74 | 181.48 | 23.24 |
| Array Hash NG 20480K<sup>a</sup> | 11,127.66 | 100.30 | 82.64 | 165.28 | 23.40 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 96.98 |
| HAT-trie NG 1K/8K | 87.00 |
| ART (malloc) | 192.43 |
| ART (arena) † | 146.50 |
| LibART | 184.48 |
| ARTSync †‡ | 174.22 |
| Blart | 234.37 |
| UnoDB | 213.30 |

‡ ARTSync reported 998 fewer keys deleted than were inserted (498,737,399 of 498,738,397). See 4.5.

Sample:

```text
79604667534
31517174752
59210737448
4424351020
63625777073
```

</details>

<details>
<summary><b>3.13 MongoDB primary keys, 800M</b> (24-character hex keys, self-search)</summary>

The keys are shuffled but share long prefixes. At this scale the ARTs with the largest footprints (ART (malloc), LibART, Blart and UnoDB, each exceeding the machine's 64 GiB of RAM) start swapping, which dominates their search and delete times. ARTSync and ART (arena) fit in RAM, but the HAT-trie NG needs less than half of their memory and also stays in RAM. This is the point of the test: memory per key determines how many keys fit in RAM before performance collapses. The ART times are averages over 2 runs; the swapping ARTs varied by up to ~20% between the two runs (e.g. ART (malloc) searched in 66.5s and 81.3s).

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 24,352.61 | 33.64 | 17.60 | 22.00 | 31.92 |
| HAT-trie NG 1K/8K | 27,551.90 | 29.20 | 15.43 | 19.29 | 36.11 |
| ART (malloc) | 66,472.38 | 45.77 | 73.92 | 92.40 | 87.13 |
| ART (arena) | 57,091.96 | 38.23 | 34.38 | 42.98 | 74.83 |
| LibART | 78,678.99 | 52.52 | 193.56 | 241.94 | 103.13 |
| ARTSync | 54,308.01 | 59.98 | 36.85 | 46.06 | 71.18 |
| Blart | 107,653.89 | 79.95 | 385.05 | 481.31 | 141.10 |
| UnoDB | 106,560.89 | 73.09 | 416.65 | 520.82 | 139.67 |
| Array Hash NG 2048K<sup>a</sup> | 25,598.96 | 580.47 | 462.39 | 577.98 | 33.55 |
| Array Hash NG 4096K<sup>a</sup> | 25,743.59 | 386.50 | 314.31 | 392.89 | 33.74 |
| Array Hash NG 8192K<sup>a</sup> | 26,003.03 | 283.26 | 228.08 | 285.11 | 34.08 |
| Array Hash NG 12288K<sup>a</sup> | 26,149.79 | 246.97 | 202.40 | 253.00 | 34.28 |
| Array Hash NG 16384K<sup>a</sup> | 26,342.68 | 224.75 | 186.84 | 233.55 | 34.53 |
| Array Hash NG 20480K<sup>a</sup> | 27,132.05 | 208.37 | 174.94 | 218.67 | 35.56 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 27.47 |
| HAT-trie NG 1K/8K | 25.12 |
| ART (malloc) | 99.17 |
| ART (arena) † | 41.34 |
| LibART | 162.73 |
| ARTSync † | 63.33 |
| Blart | 405.10 |
| UnoDB | 444.31 |

Sample:

```text
64e3f55d2a9d618844114b83
64e3f55d02ad57a5a93de772
64e3f55df78be9207e80bd2e
64e3f55d31694ff19ba7eba0
64e3f55d4292d0f434fbcfde
```

</details>

<details>
<summary><b>3.13.1 MongoDB primary keys, 600M</b> (same key format, smaller run)</summary>

| Data structure | Vsize (MiB) | Build (s) | Search (s) | Search ns/op | Bytes/key |
|---|--:|--:|--:|--:|--:|
| HAT-trie NG 512/8K | 18,265.47 | 25.26 | 13.20 | 22.00 | 31.92 |
| HAT-trie NG 1K/8K | 20,665.83 | 21.92 | 11.58 | 19.30 | 36.12 |
| ART (malloc) | 49,854.63 | 32.71 | 25.55 | 42.58 | 87.13 |
| ART (arena) | 42,819.66 | 27.98 | 25.68 | 42.80 | 74.83 |
| LibART | 59,011.02 | 36.71 | 28.01 | 46.68 | 103.13 |
| ARTSync | 40,765.33 | 44.45 | 27.56 | 45.93 | 71.24 |
| Blart | 80,741.74 | 57.25 | 188.94 | 314.90 | 141.11 |
| UnoDB | 79,922.83 | 52.36 | 197.87 | 329.78 | 139.68 |
| Array Hash NG 2048K<sup>a</sup> | 19,238.19 | 359.48 | 294.44 | 490.73 | 33.62 |
| Array Hash NG 4096K<sup>a</sup> | 19,389.20 | 252.10 | 196.80 | 328.00 | 33.89 |
| Array Hash NG 8192K<sup>a</sup> | 19,573.60 | 191.99 | 155.66 | 259.44 | 34.21 |
| Array Hash NG 12288K<sup>a</sup> | 19,758.76 | 167.87 | 139.18 | 231.96 | 34.53 |
| Array Hash NG 16384K<sup>a</sup> | 20,908.53 | 152.19 | 127.82 | 213.03 | 36.54 |
| Array Hash NG 20480K<sup>a</sup> | 21,835.04 | 140.79 | 118.51 | 197.52 | 38.16 |

<sup>a</sup> Array Hash NG: included to broaden the perspective of performance only. This is not a like-for-like comparison, as an array hash does not support efficient sorted access to keys. The number is the number of hash slots (K = 1024).

**Self-delete** (seconds to delete every key, using the same dataset; † not like-for-like: memory is not (fully) released on delete, see 2.5):

| Data structure | Delete (s) |
|---|--:|
| HAT-trie NG 512/8K | 20.59 |
| HAT-trie NG 1K/8K | 18.85 |
| ART (malloc) | 39.11 |
| ART (arena) † | 30.69 |
| LibART | 35.56 |
| ARTSync † | 47.24 |
| Blart | 127.21 |
| UnoDB | 210.75 |

</details>

<br />

<br />

## 4. Conclusion

### 4.1 What the data shows

**Memory.** On every dataset with keys with an average length up to ~30 bytes, the stock HAT-trie NG reserved 1.6-2.8x less memory than the most space-efficient ART, which was usually ARTSync.

- 800M MongoDB keys: 24,353 MiB vs 54,308 MiB (ARTSync), a difference of 29,955 MiB.
- 500M inodes: 8,957 MiB vs 24,953 MiB (ARTSync), a difference of 15,995 MiB.
- 28.8M distinct words: 815 MiB vs 1,460 MiB (ARTSync).

**Search.** The stock HAT-trie NG searched 1.5-3.2x faster than the best ART on these datasets (a tie on the tiny login names dataset).

- 28.8M distinct words: 2.1s vs 3.9s.
- 500M inodes: 63.1s vs 98.3s.
- 800M MongoDB keys: 17.6s vs 36.8s for the best ART (ARTSync), i.e. 2.1x faster. The four ARTs that exceeded RAM and swapped (ART (malloc), LibART, Blart and UnoDB) took 74-417s, i.e. 4.2-24x slower (see 3.13). At 600M keys, where the HAT-trie NG needs ~18 GiB and the best ARTs ~40-42 GiB, the HAT-trie NG was still ~1.9x faster than the best ART (13.2s vs 25.6s for ART (malloc)), and Blart and UnoDB, which swapped, were 14-15x slower.

**Skewed (repeated) search.** This is what a cache actually does, and it is often overlooked. After indexing the 28.8M distinct words, searching with 752M words (only 1.4M unique), the best ART (ARTSync) took 36.6s and the stock HAT-trie NG 13.3s, while using about 647 MiB less memory. Overall, every ART took 2.5-3.2x longer than the stock HAT-trie NG under skewed search (3.2 and 3.3).

**Build.** The stock HAT-trie NG built 1.3-2.5x faster than the best ART on unsorted and skewed data (1.3-1.8x on inodes and MongoDB keys).

**Long keys of exactly 4 KiB (3.10.1).** At stock settings the HAT-trie NG was 5% larger than the most space-efficient ART (29,176 MiB vs 27,690 MiB for ARTSync), 3.0x slower to build (11.08s vs 3.64s for ART (malloc); ART (arena) took 3.48s, i.e. 3.2x faster) and 29% slower to search (3.67s vs 2.84s). Tuning reverses much of this. With 6K/2K (an average load factor of 0.33) it needed 27,680 MiB (level with ARTSync), built in 2.82s (1.29x faster than the best ART) and searched in 2.10s (1.35x faster); the AVX2 build took 2.76s and 2.01s. 4K/2K used the least memory of all the settings and ARTs tested (27,663 MiB).

**Delete.** The like-for-like comparison is against the ARTs that free memory on delete, as the HAT-trie NG does: ART (malloc), LibART, UnoDB and Blart. ART (arena) and ARTSync do not release all memory (see 2.5), so they are shown separately (†).

- Keys up to ~30 bytes: the stock HAT-trie NG deleted all keys 1.2-2.6x faster than the best freeing ART (usually LibART), e.g. 28.8M distinct words: 4.1s vs 6.3s; 500M inodes: 97.0s vs 184.5s (LibART). In the skewed-delete variant of 3.3 (index of the distinct words, deleted with the skewed file) it was 20.3s vs 34.4s (LibART).
- MongoDB keys: 20.6s vs 35.6s (LibART, the best freeing ART here) at 600M (1.7x) and 27.5s vs 99.2s (ART (malloc)) at 800M (3.6x). The ARTs that exceed RAM at 800M (see 3.13) were slower still (LibART 162.7s, Blart 405.1s, UnoDB 444.3s), and their delete times varied by up to ~10% between runs because of swapping.
- SHA512 (128 bytes): 46.4s for the stock HAT-trie NG vs 52.7s for LibART (1.14x faster), and 30.3s with 4K/8K (1.74x faster than LibART).
- Long keys are where the stock HAT-trie NG is slower: ~1.4 KiB paths took 19.4s vs 6.1s for LibART (6.7s for Blart), and ~11 KiB paths 8.98s vs 3.63s. Tuning closes most of the gap: 16K/8K took 6.4s (8K/8K 7.1s) on the ~1.4 KiB paths, which is on par with ART (malloc) (6.4s) and 5% behind LibART, and 15K/2K took 3.89s on the ~11 KiB paths (about 7% slower than LibART; 3.75s, 3% slower, with AVX2).
- Keys of exactly 4 KiB (3.10.1): the stock HAT-trie NG took 6.16s vs 3.09s for LibART (2.0x slower), while 6K/2K took 2.63s (1.17x faster than LibART).
- All the ARTs deleted the ~1.4 KiB paths in about 5.7-6.7s (ART (malloc) 6.4s, LibART 6.1s, Blart 6.7s, ART (arena) 5.7s, ARTSync 6.7s), but ART (arena) and ARTSync do not release all memory (†).

### 4.2 Tuning the HAT-trie NG

Out of the box, the HAT-trie NG slows down as keys get long. With 512 slots and 8192 strings, a full bucket has an average load factor of 16 strings per slot. That is fine for short keys, but for long strings each slot's dynamic array gets more costly to scan and to resize (more allocator overhead and fragmentation). The fix is the same as for any hash table: lower the average load factor, by adding slots and, for very long keys, by also lowering the bucket capacity. This costs little memory because the HAT-trie NG starts out so space-efficient.

| Average key length | Setting | Result |
|---|---|---|
| up to ~30 bytes | **512/8K** (stock) | 1.6-2.8x smaller than the best ART, 1.5-3.2x faster search |
| up to ~30 bytes, speed over RAM | 1K/8K | 10-28% faster search for 8-39% more memory (excluding the tiny 3.9 dataset); still smaller than every ART |
| ~128 bytes | **512/8K** (stock) | 26,381 MiB, 46.3s build, 25.0s search: smaller and faster to search than every ART, and faster to build than every ART except ART (arena); 46.4s delete (LibART: 52.7s) |
| ~128 bytes, speed over RAM | 4K/8K (avg. load factor 2) | 27,006 MiB (+2%), 21.3s build, 14.7s search: faster to build and search than every ART (including ART (arena)) and still smaller; 30.3s delete |
| ~128 bytes, minimum memory | 2K/8K | 25,951 MiB (smallest of all), 27.8s build, 17.1s search; 36.1s delete |
| ~1.4 KiB | **16K/8K** (avg. load factor 0.5) | 27,641 MiB, 6.7s build, 4.4s search: beats every ART on time, 161 MiB under ARTSync; 6.4s delete (LibART: 6.1s) |
| ~1.4 KiB, minimum memory | 8K/8K | 27,250 MiB (smallest of all), 7.4s build, 4.8s search; 7.1s delete |
| 4 KiB (every key) | **6K/2K** (avg. load factor 0.33) | 27,680 MiB (level with the smallest ART, ARTSync: 27,690 MiB), 2.8s build, 2.1s search: faster to build and search than every ART; 2.6s delete (LibART: 3.1s) |
| 4 KiB (every key), minimum memory | 4K/2K (avg. load factor 0.5) | 27,663 MiB (smallest of all, including every ART; ARTSync: 27,690 MiB), 3.0s build, 2.2s search; 2.9s delete |
| ~11 KiB | **15K/2K** (avg. load factor ~0.13) | 56,870 MiB, 6.9s build, 3.4s search (AVX2: 3.3s); ART is ~6% faster to search (ART (malloc): 3.24s), ~94 MiB smaller (ARTSync), and the HAT-trie NG takes ~24% longer to build (ART (malloc): 5.6s; ART (arena): 5.6s); 3.9s delete (LibART: 3.6s) |

Rule of thumb: keep the average load factor (capacity / slots) around 16 for short and ~128-byte keys (the stock setting works well there; raising the slots to 2K-4K buys more speed at ~128 bytes), and at or below 0.5 for ~1 KiB keys and longer (0.33-0.5 worked best at 4 KiB, and ~0.13 was used at ~11 KiB). The `slots` and `capacity` are plain arguments to `bench_hat.sh`, so you can try your own. Delete time on long keys is the most sensitive to the load factor: on the 20M long paths it fell from 19.4s at 512/8K to 7.1s at 8K/8K (6.4s at 16K/8K), for the 4 KiB keys from 6.16s at 512/8K to 2.63s at 6K/2K, and for the ~11 KiB paths from 8.98s at 512/8K to 3.89s at 15K/2K.

The average key lengths tested were up to ~31 bytes, 128 bytes, ~1.4 KiB, 4 KiB (every key) and ~11 KiB. No dataset had an average key length between ~31 and 128 bytes, or between 128 bytes and ~1.4 KiB, so those thresholds are interpolated. (Several datasets do contain keys of those lengths, e.g. URLs up to 560 bytes and page titles up to 255 bytes, but their averages are much shorter.) If your average key length falls in between, benchmark your own data.

### 4.3 Where ART wins

- **Very long keys at stock HAT-trie NG settings.** At ~1.4 KiB per key (on average) ARTSync was smaller (27,802 MiB vs 30,158 MiB), ART (arena) built ~4.2x faster (7.27s vs 30.31s; ART (malloc): 4.0x, 7.52s) and ARTSync searched ~2.1x faster (4.86s vs 10.28s). ART handles very long strings well out of the box. The tuned HAT-trie NG can match or beat all ARTs, but needs tuning (see 4.2). At 4 KiB per key (every key), ARTSync was 5% smaller (27,690 MiB vs 29,176 MiB), ART (arena) built 3.2x faster (3.48s vs 11.08s; ART (malloc): 3.0x, 3.64s) and the ARTs searched ~1.3x faster (ART (malloc): 2.84s vs 3.67s). At ~11 KiB per key, ARTSync was 6% smaller (56,775 MiB vs 60,353 MiB), ART (malloc) built ~12x faster (5.55s vs 68.01s; ART (arena): 5.58s) and searched 1.3x faster (3.24s vs 4.37s). At ~128 bytes (SHA512) it is different: the stock HAT-trie NG is smaller and faster to search than every ART, and only ART (arena) builds faster (38.5s vs 46.3s).
- **Sorted and partially sorted bulk loads at stock HAT-trie NG settings.** ART (arena), as a result of its allocator, built 10-22% faster on sorted and partially sorted data (3.6, 3.7, 3.7.1), and ART (malloc) built 2% and 9% faster on 3.6 and 3.7. The stock HAT-trie NG was still 1.7-2x smaller and 1.5-1.8x faster to search on those datasets. A tuned HAT-trie NG, however, can match or rival their build performance.
- **Deleting long keys at stock HAT-trie NG settings.** ART (malloc), LibART and Blart, which free every leaf, deleted the ~1.4 KiB paths in 6.4s, 6.1s and 6.7s, against 19.4s for the stock HAT-trie NG (3.2x slower than LibART); on the ~11 KiB paths it was 3.65s and 3.63s (ART (malloc), LibART) vs 8.98s stock. A tuned HAT-trie NG closes most of the gap: 6.4s with 16K/8K on the ~1.4 KiB paths (on par with ART (malloc), 5% behind LibART), 2.63s with 6K/2K on the 4 KiB keys (faster than LibART's 3.09s, against 6.16s stock), and 3.89s with 15K/2K on the ~11 KiB paths (about 7% slower than LibART). (ART (arena) is faster still, e.g. 5.7s on the ~1.4 KiB paths, but does not release all memory.)

### 4.4 When to use which

| Situation | Choice |
|---|---|
| Cache or index of short/medium keys (IDs, words, hosts, URLs, inodes), memory-constrained, repeated lookups | HAT-trie NG, stock 512/8K |
| Same, but you can spend more RAM for speed | HAT-trie NG 1K/8K |
| Keys of ~128 bytes | HAT-trie NG (the stock setting is already smaller and faster to search than every ART; 4K/8K for more speed, 2K/8K for the least memory) |
| Keys of ~1 KiB or more, and you can set the parameters | HAT-trie NG, tuned (see 4.2): e.g. 16K/8K at ~1.4 KiB, 6K/2K at 4 KiB, 15K/2K at ~11 KiB (where it matches the ARTs in space but is ~24% slower to build) |
| Keys of ~1 KiB or more, and you cannot tune | ART (at ~1.4-4 KiB: ARTSync for least memory, ART (arena) for the fastest build but it requires more space; at ~11 KiB the ARTs are within ~0.5% of each other in space, and ART (malloc) builds and searches fastest) |
| Delete-heavy workloads with long keys (~1 KiB or more), and you cannot tune | ART (ART (malloc), LibART and Blart deleted fastest at stock HAT-trie NG settings; a tuned HAT-trie NG is on par at ~1.4 KiB, faster at 4 KiB and ~7% slower (3% with AVX2) at ~11 KiB) |
| Hundreds of millions of keys on a RAM-limited machine | HAT-trie NG: it keeps ~2-3x more keys in RAM before swapping |
| Bulk-loading sorted or nearly sorted keys, build time matters most, and you cannot tune | ART (arena) (and, narrowly, ART (malloc)) builds faster than the stock HAT-trie NG, but ART (arena) requires more space; the stock HAT-trie NG is still smaller and faster to search |
| Keys longer than 32,767 bytes | ART (my HAT-trie NG supports keys up to 32,767 bytes) |

### 4.5 Scope and limitations

- This measures **space, insert (build), search and delete (self-delete)**, nothing else; and for the Array Hash NG, only **space, insert (build) and search** were measured. In my own tests, the HAT-trie NG's update performance was about as fast as its search performance. I did not measure update performance for the ART implementations. Ordered iteration and concurrent access are not evaluated (ARTSync includes concurrent variants; the HAT-trie NG here is single-threaded, though it can readily be engineered for concurrent access if needed).
- One machine, one OS, one compiler; all results are averages of 2 runs. ART (arena) and ARTSync's key store do not release all memory on delete, so their delete times are not like-for-like.
- ARTSync reported fewer keys deleted than inserted on four datasets (3.2, 3.5, 3.8, 3.12), which looks like a bug in the library rather than in the benchmark wrapper. A likely root cause (unconfirmed; debugging ARTSync is beyond the scope of this work): when a Node16 shrinks to a Node4 on delete, `N16::copyTo` copies a fixed 3 slots (`N16_shrink`) even though only 2 are valid after the removal, leaving a stale entry in the new Node4. A minimal case (NUL-terminated keys, as in the wrapper): insert `bddcabbdbd`, `ba`, `bcdbdbdd`, `b`, `bbbacd`, then delete `bddcabbdbd`, `bcdbdbdd` and `bbbacd`; a lookup of `bbbacd` still succeeds afterwards. ARTSync also aborted with a heap-corruption error (`corrupted size vs. prev_size while consolidating`) in the skewed-delete test of 3.3, which is probably linked to the same bug. Only deletes are affected, so the build and search results are not.
- The tuned HAT-trie NG settings were chosen after seeing results on each dataset (except for 1K/8K, which was included in every test run), whereas ART has no comparable tuning knobs.
- I wrote the HAT-trie NG and one of the ARTs (which has two flavours, malloc and arena). The four third-party ARTs are included as independent baselines. UnoDB ran out of memory (RAM and swap) on four datasets (SHA512, SHA512x32 and both long-path datasets), so it has no results there (marked with a hyphen). These results apply to the ART implementations compared here, not necessarily to every ART.
- The HAT-trie NG stores length-encoded keys, using up to 2 bytes per key. Thus, the current implementation can only support keys of up to 32,767 bytes, and it assumes that the caller makes sure strings do not exceed this length. We could use 3-byte length-encoded keys (or an unsigned 2-byte length for a limit of 65,535), but that is beyond the scope of this work.
- My current implementation of the HAT-trie NG does not include prefix search or sorted output, as these were outside the scope of this work and my project had no need for them. Nonetheless, the HAT-trie NG natively supports sorted access, so implementing prefix search is relatively straightforward. If sorted output is required, consider how burst sort works (see the example in my GitHub repo) and apply the same principles here.
- Note that for strings longer than 1024 bytes, the HAT-trie NG uses a sampling-based hash function. After conducting some preliminary experiments, I found sampling to be a more suitable approach for the HAT-trie NG for long keys, rather than full hashing. This approach, however, may increase the probability of hash collisions within buckets. We thus typically have to add more slots to compensate. Nonetheless, the overall performance gain relative to space requirements can remain competitive, as evident with the empirical data presented above. 
- The datasets cannot be distributed (they are large), but the benchmark source, scripts and instructions are in this repository so you can run your own data.

---

## References

- V. Leis, A. Kemper, T. Neumann. *The Adaptive Radix Tree: ARTful Indexing for Main-Memory Databases.* IEEE ICDE 2013: 38-49
- N. Askitis, R. Sinha. *Engineering scalable, cache and space efficient tries for strings.* VLDB J. 19(5): 633-660 (2010)
- N. Askitis, R. Sinha. *HAT-trie: A Cache-Conscious Trie-Based Data Structure For Strings.* ACSC 2007: 97-105
- N. Askitis. *Efficient Data Structure for Cache Architectures.* PhD Thesis, RMIT University, 2007
- N. Askitis, J. Zobel: *Cache-Conscious Collision Resolution in String Hash Tables.* SPIRE 2005: 91-102
