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

# HAT-trie NG: concurrent wrapper

A small thread-safe (`_ts`) wrapper for [HAT-trie NG](../README.md), the single-threaded HAT-trie in this repository. It adds a readers/writers lock around the existing API so that several threads can share one trie. The HAT-trie NG source is not modified.

## How it works

Every API function has a `_ts` twin with the same arguments and return value, plus a pointer to a `HAT_trie_ts` handle (the trie and its lock).

| Mode | Functions | Behaviour |
|---|---|---|
| Shared | `search`, `get_stats`, `version` | Run concurrently with each other |
| Exclusive | `insert`, `update`, `remove`, `destroy` | One at a time, with no readers running |

The lock is writer-preferring: once an exclusive call is waiting, new shared calls queue behind it, so writers are not starved by a steady stream of searches.

`update` is exclusive because it overwrites a payload pointer that is stored unaligned inside a packed bucket, so a concurrent search could read a torn value.

**Lock implementation** (chosen at compile time):

- **Linux (glibc):** `pthread_rwlock_t` with `PTHREAD_RWLOCK_PREFER_WRITER_NONRECURSIVE_NP`.
- **Other platforms (e.g. macOS, musl):** one `pthread_mutex_t` plus two condition variables.

This is a single lock over the whole trie, so any write pauses all readers. It suits read-heavy workloads.

## Files

| File | Purpose |
|---|---|
| `nikolas_askitis_hat_trie_ng_ts.h/.c` | The wrapper |
| `test_ts.c` | Concurrent stress test (4 writers, 4 readers) |
| `Makefile` | Build and test |
| `nikolas_askitis_hat_trie_ng.h/.c` | Symlinks to the parent directory, created by `make links` |

## Build and test

```sh
make links        # symlink the HAT-trie NG .c/.h from the parent directory
make              # compile the wrapper object
make test         # stress test under ThreadSanitizer
make test-plain   # stress test without the sanitizer
make clean
```

The wrapper compiles the HAT-trie NG `.c` directly, so no `.a` is needed. Override `HAT_DIR` / `HAT_NAME` if your layout or file names differ.

## Usage

```c
#include "nikolas_askitis_hat_trie_ng_ts.h"

HAT_trie_ts t;
HAT_trie_init_ts(&t, DEFAULT_HASH_SLOTS, DEFAULT_BUCKET_LIM);   // before sharing with threads

// from any thread:
HAT_trie_insert_ts(&t, (unsigned char *)"key", 3, payload);
HAT_trie_update_ts(&t, (unsigned char *)"key", 3, new_payload);

void *out = NULL;
HAT_trie_search_ts(&t, (unsigned char *)"key", 3, &out);

HAT_trie_remove_ts(&t, (unsigned char *)"key", 3);

HAT_trie_destroy_ts(&t);                                        // after all threads are finished
```

Build it into your own program with:

```sh
cc -O3 -std=gnu11 -pthread -I. my_app.c nikolas_askitis_hat_trie_ng_ts.c nikolas_askitis_hat_trie_ng.c -o my_app
```

Rules:

- `HAT_trie_init_ts()` must finish before the trie is shared.
- `HAT_trie_destroy_ts()` must be called only after every other thread has stopped using the trie.
- Payload pointers returned by search are owned by you. The wrapper protects the trie, not the data the payloads point to.

## Compile-time options

Pass these with `EXTRA`, e.g. `make test EXTRA=-DHAT_TS_PORTABLE_LOCK`. Run `make clean` first when changing them for `make`. Options that change the lock layout must be defined for every file that includes the header.

| Option | Effect |
|---|---|
| `HAT_TS_PORTABLE_LOCK` | Use the mutex/condvar lock even on glibc |
| `HAT_TS_SEARCH_EXCLUSIVE` | Make `search`, `get_stats` and `version` exclusive. Use only if search ever mutates the trie |
| `HAT_TS_UPDATE_SHARED` | Run `update` as shared. Use only if payload loads and stores have been made atomic and aligned |
| `HAT_TRIE_BASE_HEADER` | Name of the base header, if not `"nikolas_askitis_hat_trie_ng.h"` |

## Why a wrapper?

A readers/writers lock around the whole trie is a deliberately simple approach to concurrency, and it is effective for the following reasons.

**It does not touch the HAT-trie NG source.** The data structure keeps exactly the layout and code paths it has today, so single-threaded users pay nothing in time or space. Programs that never share a trie between threads can keep using the plain API and never see the wrapper. Programs that do share one add this directory and call the `_ts` functions, and the only cost is one lock acquire and release per call.

**Finer-grained locking has real costs.** The usual alternative is to build locks into the data structure itself, with locks on individual trie nodes and buckets so that threads working in different parts of the trie don't block each other. That can raise concurrent throughput, but it is likely to cost more than it gains:

- **Space.** Each pointer in a trie node might need its own atomic lock or version word, which makes every node bigger. HAT-tries are compact because their nodes and buckets are packed tightly, so a larger node footprint works against one of their main advantages.
- **Traversal time.** Every step down the trie would pay for an atomic operation or a lock check, even when only one thread is running.
- **Buckets.** A bucket contains hash slots, which in turn may need their own locks, so the same space and time costs apply again at a finer level.
- **Cache behaviour.** Bigger nodes mean fewer of them fit in cache, and the extra synchronisation touches more cache lines. For a cache, where the response time of each individual lookup matters most, a design that speeds up many-core throughput at the expense of single-thread latency and memory use can be a net loss.

**It suits read-heavy workloads such as caches.** Searches share the lock and run in parallel, and the lock is cheap when uncontended, so lookups keep the single-threaded speed of the underlying trie. Writes briefly pause readers, which is acceptable when inserts, updates and removals are the minority of operations.

If you have a write-heavy workload, fine-grained locking inside the trie may still be worth the effort. It needs careful design and measurement against the single-threaded baseline, because the space and per-lookup costs above can outweigh the concurrency gains.

## License

GPL-3.0-only, the same as HAT-trie NG. See `LICENSE`. Commercial licensing is available; see the file headers *(i.e., nikolas_askitis_hat_trie_ng_ts.h)* for contact details.
