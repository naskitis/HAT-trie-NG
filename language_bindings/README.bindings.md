<!--
  Project: HAT-trie NG
  Version: 1.0
  File:    README.bindings.md

  Copyright (C) 2026 Dr. Nikolas Askitis

  This file is part of HAT-trie NG.

  Licensed under the GNU General Public License
  version 3.0 only (GPL-3.0-only). See LICENSE for details.
  SPDX-License-Identifier: GPL-3.0-only
-->

# HAT-trie NG language bindings

## Quick start

1. Make a directory for the bindings, unzip into it, and copy your two HAT-trie NG files next to the `Makefile`:

        my-bindings/
          Makefile
          nikolas_askitis_hat_trie_ng.c      <- yours
          nikolas_askitis_hat_trie_ng.h      <- yours
          capi/  bindings/  example-bindings/  scripts/  tests/  ...

2. Run:

        make

That is the whole thing (`make` and `make all` are the same). It:

1. checks that every tool is installed and, for anything missing, shows exactly what it would install and asks first
   (apt packages with sudo; Zig and the Emscripten SDK into `./.tools`, no sudo);
2. asks whether you want **thread-safe** bindings (the default, just press Enter) or **single-threaded** bindings
   (see the next section);
3. builds the shared library, the native extensions and the browser module and stages every package;
4. runs every binding through the shared tests and a 10,000-key random workload (plus the multi-threaded stress test
   when you chose thread-safe);
5. runs every example.

It stops at the first failing test. A failed browser build never stops the other bindings. If the two HAT-trie NG files
are missing, `make` says so straight away and does nothing else.

`make help` prints the list of targets and options.

## Thread-safe or single-threaded?

During `make` you will see this question (after the tools check, before anything is compiled):

    How should the bindings be built?
      [1] Thread-safe   (default)
      [2] Single-threaded
    Choose 1 or 2 [1 = thread-safe]:

| | **Thread-safe** (default) | **Single-threaded** |
|---|---|---|
| What it is | A transparent wrapper puts a lock around the HAT-trie NG | The HAT-trie NG is called directly, no locks |
| Your code | Exactly the same | Exactly the same |
| One `HAT_trie` shared by several threads | Safe | **Not safe** |
| Speed | Locks may add a small cost to each call | May be a touch faster |
| Choose it when | Anything concurrent: web servers, worker pools, goroutines, ... (or when unsure) | Each `HAT_trie` is only ever used by one thread at a time |

Things worth knowing:

* **Skip the question:** `make THREADING=safe` or `make THREADING=single` (also `THREADING=single make`). When nobody is
  at the keyboard (a script, CI: no terminal) `make` takes the default, thread-safe, without asking.
* **Your answer is remembered** in `build/.threading`, so `make test-bindings`, `make bench` and the other targets
  use the same mode. To switch, run `make` again and answer the other way (everything that depends on the mode is
  rebuilt automatically), or use `make clean` to forget the answer.
* When the build finishes, `make` reminds you which kind you got ("Single-threaded bindings have now been created.")
  and then runs the tests that make sense for it. In single-threaded mode the multi-threaded tests are skipped, since
  they would be testing locks that are not there.
* The **browser (WebAssembly) build is always single-threaded**, in either mode: a browser runs it on one thread.
* A binding package you copy out of `bindings/` keeps the mode it was built in.

## Build options: what to type

Options go on the `make` command line, as `NAME=value`, before or after the target:

    make THREADING=single                                  # skip the question, build single-threaded
    make DEFS=-DHAT_TS_SEARCH_EXCLUSIVE                    # one extra -D option
    make DEFS="-DHAT_TS_SEARCH_EXCLUSIVE -DHAT_TS_UPDATE_SHARED"   # several: put them all inside the quotes
    make bindings THREADING=safe DEFS=-DHAT_TS_SEARCH_EXCLUSIVE    # combine freely

(`DEFS` is just the list of `-D...` options you would give a C compiler. You never write `make -DNAME`.)

| You type | What it does |
|---|---|
| `THREADING=safe` / `THREADING=single` | Answers the thread-safe / single-threaded question for you. This is the only switch you need for choosing the mode; it adds `-DHAT_CAPI_SINGLE_THREADED` for you when you pick `single`. |
| `DEFS=-DHAT_TS_PORTABLE_LOCK` | Use the mutex/condition-variable lock even on glibc (the default there is `pthread_rwlock_t`, which is cheaper when uncontended). Handy for comparing the two or for testing the fallback used on macOS. Thread-safe build only. |
| `DEFS=-DHAT_TS_SEARCH_EXCLUSIVE` | Searches (and `get_stats` / `version`) take the exclusive lock instead of the shared one, so they stop running in parallel. Only needed if your HAT-trie NG's `search` ever modifies the trie (a move-to-front on a hit, say). Thread-safe build only. |
| `DEFS=-DHAT_TS_UPDATE_SHARED` | `update` takes the shared lock, so updates run in parallel with searches. **Unsafe unless** your HAT-trie NG reads and writes the payload atomically and aligned (today it is stored unaligned inside a packed bucket, which is why `update` is exclusive by default). Thread-safe build only. |
| `NATIVE=1` | Builds the shared library, the Python and Node extensions and the C baseline of `make bench` with `-march=native`. Not portable: it can crash with SIGILL on an older CPU. The Rust, Go, PHP, Elixir, R and MATLAB packages compile the C sources with their own toolchains and do not see it. |
| `SKIP_CHECK=1` | Skips the tools check. |
| `YES=1` | Installs missing tools without asking (and takes the default for the thread-safe question). |
| `NO_INSTALL=1` | Only reports what is missing, never installs. |
| `WASM_MEM=native` | True wasm64 browser build (Chrome/Edge 133+, Firefox 134+, no Safari). |
| `CORE=4` | With `make bench` only: run the benchmarks on CPU core 4 (see below). |

**`-DHAT_TRIE_BASE_HEADER` is already switched on.** The Makefile passes
`-DHAT_TRIE_BASE_HEADER='"nikolas_askitis_hat_trie_ng.h"'` for you, which is why the files must be called
`nikolas_askitis_hat_trie_ng.c` and `.h`, so there is nothing to type. (The same name is also the built-in default of the
C sources, so compiling by hand without `make` works too.) It only matters if you compile the C sources yourself and
your header has a different name; then add the flag to your compiler command, with single quotes around the double
quotes: `cc ... -DHAT_TRIE_BASE_HEADER='"my_header.h"' ...`.

Good to know: apart from the thread-safe / single-threaded answer, options are **not** remembered. Every `make` command
that builds something stages the packages again with the options it was given, so repeat `DEFS=...` on each command, for
example `make test-bindings DEFS=-DHAT_TS_SEARCH_EXCLUSIVE`.

## Every make target

    make                     same as make all
    make all                 tools check -> thread-safe/single-threaded question -> build -> all tests -> all examples
    make bindings            tools check -> question -> build (no tests)
    make test-bindings       tests/vectors.tsv and a 10,000-key random workload through every binding
    make test-examples       every example in example-bindings/   (alias: make test-samples)
    make test                test-threads + test-bindings + test-examples
    make test-threads        fast multi-threaded stress test, built from your real sources
    make test-threads-tsan   the same under ThreadSanitizer
    make bench               per-call cost of every binding against a direct C call
    CORE=4 make bench        the same, on CPU core 4
    make wasm                only the browser build (bindings/web/hat_trie_wasm.js)
    make lib                 only build/libhat_trie.{so|dylib} and build/libhat_trie.a
    make clean               remove build/ (this also forgets the thread-safe/single-threaded answer)
    make clean-bindings      remove everything staged into bindings/ and example-bindings/
    make distclean           both of the above, plus ./.tools (the Zig and Emscripten installs)
    make help                this list, plus the options

`./scripts/check_toolchains.sh` runs the tools check on its own. Tested on Ubuntu; elsewhere it lists what to install.

### The multi-threaded tests

    make test-threads                # fast, real sources
    make test-threads-tsan           # same under ThreadSanitizer

Both compile `tests/test_threads.c` together with the C API and your HAT-trie NG sources and hammer one shared handle:
4 writer threads (insert, update and remove their own keys), 4 reader threads (search random keys; a reader may only
ever see "absent", the old value or the new value, never a torn one), 8 threads churning the same 64 keys, and a thread
calling `get_stats` and `version`. Every return code is checked, and the final contents are verified. The first is the
quick check; the second is the same test under ThreadSanitizer, which reports any data race the locking lets through
(slower; needs libtsan, the ThreadSanitizer runtime of your compiler). `make all` runs the first one. Both are for the
thread-safe build and say "skip" in single-threaded mode; to run them anyway, `make THREADING=safe test-threads`.

`tests/test_threads.py`, the Go `concurrent_test.go` and the Rust `tests/threads.rs` do the same through those bindings
(they run inside `make test-bindings`).

### Benchmarking on a chosen CPU core

    make bench               # not pinned: the OS puts the benchmarks on any core
    CORE=4 make bench        # every benchmark runs on CPU core 4
    make bench CORE=4        # the same thing

Use this when you have a core set aside for benchmarking (for example one isolated with the `isolcpus=` kernel option),
so the measurements are not disturbed by anything else. It uses `taskset`, which is part of util-linux on Linux (nothing
is pinned on systems without it, and `make` warns you). A list or range works too: `CORE=4,5`, `CORE=2-3`. The builds
that `make bench` triggers run on that core as well, so the first run takes a little longer. Without `CORE` nothing
changes: no `taskset`, no pinning.

`make bench` measures whichever mode you built (it prints which). To see what the locks cost, run it once for each
mode: `make clean`, build one mode and `make bench`, then do the same for the other.

Each `bindings/<lang>/` directory is self-contained after `make bindings`: copy it into your project. Start from
`example-bindings/<lang>/`: one minimal hello-world per language, wired to `bindings/` so it runs in place, with a
header comment saying which files to copy.

| Language | How it talks to the C code | Copy this | Use |
|---|---|---|---|
| C / C++ | direct | `capi/hat_trie_capi.{h,c}`, `capi/hat_trie_ts.{h,c}`, `capi/hat_trie_options.h` + your sources (link with `-pthread`; add `-DHAT_CAPI_SINGLE_THREADED` for the lock-free build) | `hat_new`, `hat_insert`, ... |
| Rust | `extern "C"`, C compiled in by `build.rs` | `bindings/rust/` | `HAT_trie::init(2048, 16384)?` |
| Zig | C compiled into your program by `build.zig` (no FFI) | `bindings/zig/` | `hat.HAT_trie.init(2048, 16384)` |
| Go | cgo, C compiled in | `bindings/go/` | `hat_trie.HAT_trie_init(0, 0)` |
| C# / .NET 10 | P/Invoke | `bindings/csharp/` | `new HAT_trie(2048, 16384)` (namespace `HatTrie`) |
| Java 22+ | Panama FFM (`java.lang.foreign`) | `bindings/java/dist/hat_trie.jar` | `new HAT_trie(2048, 16384)` |
| Elixir | NIF, built by Mix | `bindings/elixir/` | `HAT_trie.init(2048, 16384)` |
| Python | **CPython extension** (fallback: ctypes) | `bindings/python/hat_trie/` | `from hat_trie import HAT_trie` |
| Node.js | **Node-API addon** (fallback: koffi FFI) | `bindings/node/` | `import { HAT_trie } from 'hat_trie'` |
| PHP | **PHP extension** (fallback: ext-ffi) | `bindings/php/` | `new HAT_trie()` |
| R | `.Call`, vectorised | `bindings/r/HAT.trie/` (`R CMD INSTALL`) | `HAT_trie_insert(ds, keys, payloads)` |
| MATLAB / Octave | MEX file, vectorised | `bindings/matlab/` | `ds = HAT_trie(2048, 16384)` |
| Browser JS | WebAssembly | `bindings/web/` (after `make wasm`) | `await HAT_trie.init()` |

Names follow the C API as closely as each language allows: type `HAT_trie`, methods
`insert search update remove get_stats version destroy`, arguments `hash_slots` / `bucket_size_lim`. Go and C#
capitalise methods; R's package is `HAT.trie` (package names cannot contain `_`) with functions `HAT_trie_*`.

## Speed: how each binding calls the C code

The point of the bindings is to keep the trie's speed, so the cheapest available mechanism is used for each language.
Compiled languages (Rust, Zig, Go, C#, Java) call the C functions directly. For Python, Node and PHP the ordinary FFI
route (ctypes / koffi / ext-ffi) costs several times the lookup itself, so each ships a native extension instead and
falls back to FFI only when the extension was not built. `make bindings` builds each extension when its headers are
present (`python3-dev`, `libnode-dev`, `php-dev`); `./scripts/check_toolchains.sh` lists what is missing and offers to
install it. Select a fallback explicitly with `HAT_TRIE_BACKEND=ctypes` (Python) or `HAT_TRIE_BACKEND=koffi` (Node).

Measured with `make bench` (10,000 random keys, 1,000,000 searches, Linux x86-64). The absolute figures below used a
stand-in implementation, so look at the overhead: it is what the binding adds to every call, whatever the trie costs.

| Binding | ns / search | overhead vs direct C |
|---|---:|---:|
| C (direct) | 93 | 0 |
| Rust | 106 | +13 |
| PHP extension | 117 | +24 |
| C# | 129 | +36 |
| Java | 134 | +41 |
| Python extension | 162 | +69 |
| R (one `.Call` per batch) | 187 | +94 (per key, inside a batch) |
| Elixir NIF | 196 | +103 |
| Go (cgo) | 222 | +129 |
| Node addon | 231 | +138 |
| PHP via FFI (fallback) | 441 | +348 |
| Node via koffi (fallback) | 493 | +400 |
| Python via ctypes (fallback) | 1019 | +926 |

Run-to-run noise is around 15%, so compare overheads within one run (see "Reading the numbers" below). Keys are passed to the C code in place
(pointer + length), so none of these copies the key into a buffer first.

Zig has no FFI boundary (the C is compiled into your program) and is not in the table. R and MATLAB pay their
interpreter call overhead once per call, so pass whole vectors of keys: one R call per key costs microseconds.
Browser JS and MATLAB were not benchmarked.

### Reading the numbers

* **Method.** `make bench` builds a fresh trie in each of 5 rounds, inserts the 10,000 keys, runs one untimed search pass
  (warm-up) and then times 1,000,000 searches. Each figure is the best round. A single ~30 ms run is too noisy to compare
  bindings that differ by a few nanoseconds, and JIT languages (Java, C#, Node) need the warm-up.
* **A binding cannot be faster than C.** Every binding makes exactly one `hat_search` call per search, into the same C code
  that the C line calls, and an interpreter loop (PHP, Python) adds work on top. So an overhead of zero or below means the
  difference is smaller than the measurement noise, or that the C code behind that line was compiled differently from the
  baseline. Rust and Go compile the C sources through their own toolchains (Rust's `cc` crate adds `-ffunction-sections`
  and `-fPIC`, and also reads `RUSTFLAGS`; Go reads `CGO_CFLAGS`), which can change the code layout and, with it, the timing of a
  search that takes only tens of nanoseconds. `make bench` prints a note when such a variable is set in your shell.
* **Steadier numbers.** Run `CORE=4 make bench` (see above) two or three times and compare; use `env -u RUSTFLAGS -u CGO_CFLAGS
  make bench` for a like-for-like build; and if you use `NATIVE=1`, remember it does not reach every package.

## Payloads
The trie stores 8 bytes after each key and hands them back unchanged, so a payload is an opaque 64-bit word:
an integer, an 8-byte string (zero-padded, native byte order), or a pointer to memory you manage. Every binding
accepts all three on insert/update and returns the raw word from search; helpers convert it back
(`payload_to_bytes`, `payload_to_pointer` / `Payload::as_ptr`, `Payload.Pointer()`, ...). You own and must keep
alive any memory a pointer payload refers to. In the browser a "pointer" is an address in the module's memory
(`ds.alloc(n)`, `ds.view(addr, n)`, `ds.free(addr)`). PHP ints are signed, so words >= 2**63 read back negative;
R numerics are exact only up to 2^53, so R also takes and returns raw vectors for the full word. Node's `search`
returns a BigInt; `search_number` returns a Number without the BigInt allocation.

## Rules
**Threads.** This section describes the default thread-safe build. In a single-threaded build (`make THREADING=single`) there
are no locks and a handle must never be used by two threads at the same time; the per-language statements below (goroutines,
Rust `Send + Sync`, and so on) then no longer apply. In the thread-safe build a handle is thread-safe: any number of threads may share one. Inside the C layer (`capi/hat_trie_ts.{h,c}`:
a `pthread_rwlock_t` with writer preference on glibc/Linux, a pthread mutex plus two condition variables elsewhere,
e.g. macOS) `search`, `get_stats` and `version` run concurrently, while `insert`,
`update`, `remove` and `destroy` are exclusive. A pending insert/update/remove blocks new searches (writer preference),
so a steady stream of writes can starve readers. `update` is exclusive because it overwrites an unaligned payload inside
a packed bucket. The one rule: never destroy/close/free a handle while another thread may still be using it, and do not
use it afterwards. Per language: Go goroutines, Rust (`HAT_trie` is `Send + Sync` in the thread-safe build, methods take `&self`), Java, C#, Zig
and C threads share a handle directly; Python threads share one too (with the ctypes backend the GIL is released during
each call, with the extension backend the GIL serialises calls anyway); Node and PHP objects stay on the thread or
request that created them. The Elixir NIF keeps a per-handle readers/writers lock (for handle lifetime): in the thread-safe build
BEAM processes share a handle and their calls run in parallel (only `destroy` is exclusive; `mix test` includes a
multi-process stress test), in a single-threaded build the NIF serialises them. The browser (WebAssembly) build is single-threaded by nature
and is always compiled with `-DHAT_CAPI_SINGLE_THREADED`, which bypasses the lock. `make test-threads` (and
`make test-threads-tsan`, see above) runs a multi-threaded stress test of the C API; `tests/test_threads.py`, the Go
`concurrent_test.go` and the Rust `tests/threads.rs` do the same through those bindings.

**Keys.** A key is a C string: raw bytes (0-255) with the NUL byte as the end-of-string marker, so it must not contain a
NUL (the first pointer in every trie node is reserved for the end of the string). Keys are 0..32767 bytes and are given
as (pointer, length), exactly as HAT_trie_insert/search/update/remove take them. The trie indexes the first `length`
bytes and does not read the terminator, so the length is how you control what is indexed: `"apple\n"` with length 5 is
the key `apple` (strlen would say 6), with no need to strip the newline first. The trie works on bytes and does not care
about the text encoding. The bindings neither copy nor terminate a key, and the caller supplies the correct key and length.

**Text strings.** Where a language's key type is already a byte array, the key is passed in place: Python `bytes` and
buffers, PHP strings, Elixir binaries, R raw vectors, Node Buffers and Uint8Arrays, Go and Rust slices, C# spans, Java
`byte[]` (as a critical heap segment), MATLAB `uint8` vectors and Zig slices. A text string whose native form is not a byte
array (Python `str`, JavaScript, Java and C# `String`, MATLAB `char`: all UTF-16 or similar inside) has to be turned into
bytes first, and UTF-8 is used so the same text gives the same key from every language. That is a property of those
string types, not of the trie. It is cheap: CPython hands out ASCII `str` data directly (or a cached UTF-8 copy), Node
converts into a stack buffer, and R only translates strings that are not already UTF-8. The browser build also copies
the key into the module's memory, which JavaScript cannot share with WebAssembly.

`insert` never overwrites (returns false); use `update`. `destroy()` returns the max trie depth. Booleans come back
as native booleans.

## Notes
* Browser build: the library needs 64-bit pointers, so this is a wasm64 build, made with the official Emscripten SDK
  (installed into `./.tools` if missing). Do not use a distro `emscripten` package: its cache holds 32-bit libraries only
  and fails with `FROZEN_CACHE ... wasm64-emscripten`. The default lowers wasm64 to wasm32 with `-sMEMORY64=2` so it also
  runs in Safari/iOS; Emscripten has marked that mode deprecated, so expect a warning, and if a release removes it the
  build retries as true wasm64 (`-m64`: Chrome/Edge 133+, Firefox 134+, no Safari yet). `make wasm WASM_MEM=native`
  asks for that directly.
* MATLAB: `make bindings` builds the MEX file with Octave when it is installed; in MATLAB run `build` in
  `bindings/matlab/`. The tests and examples run under either.
* Zig: tested with 0.17.1, installed into `./.tools` (python venv + `pip install ziglang`) if you do not have it. The R package's LICENSE file is a placeholder to replace before distributing.
