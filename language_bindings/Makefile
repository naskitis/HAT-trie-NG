#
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

# 1. Detect the Operating System
UNAME_S := $(shell uname -s)

# 2. Base Compiler and Flags
CC := gcc
CFLAGS := -O3 -std=c11 -Wall -Wextra
CNATIVE_FLAG :=

# 3. Dynamic Optimization Flags based on OS
# On Linux: Use your preferred -march=native
# On macOS: Switch to -mcpu=apple-m2 (safest for Apple Silicon)
ifeq ($(UNAME_S), Linux)
    CNATIVE_FLAG = -march=native
endif
ifeq ($(UNAME_S), Darwin)
    CNATIVE_FLAG = -mcpu=native
endif

# ---------------------------------------------------------------------------
# Language bindings for the HAT-trie NG.
#
# This directory only needs your HAT-trie NG sources (BASE_SRC / BASE_HDR below) to sit next to this Makefile. Then:
#
#> make                      same as 'make all'
#> make all                  EVERYTHING, start here:
#>                             1. checks the tools (offers to install what is missing),
#>                             2. asks: thread-safe (default) or single-threaded bindings,
#>                             3. builds every binding, 4. runs every test, 5. runs every example.
#> make bindings             steps 1-3 only (no tests)
#> make test-bindings        run tests/vectors.tsv and a 10,000-key random workload through every binding
#> make test-examples        run every example in example-bindings/   (alias: make test-samples)
#> make test                 test-threads + test-bindings + test-examples
#> make test-threads         fast multi-threaded stress test of the C API on the real sources (thread-safe build only)
#> make test-threads-tsan    the same under ThreadSanitizer (needs libtsan; thread-safe build only)
#> make bench                per-call cost of every binding vs a direct C call
#> CORE=4 make bench         the same, with every benchmark pinned to CPU core 4 (taskset); no CORE = no pinning
#> make wasm                 only the browser build: bindings/web/hat_trie_wasm.js
#> make lib                  only build/libhat_trie.{so|dylib} and build/libhat_trie.a
#> make clean | clean-bindings | distclean     (distclean also removes ./.tools)
#> make help                 this list
#>
#> Options (put them on the command line, before or after the target; see README.bindings.md):
#>   THREADING=safe|single   skip the question: thread-safe (default) or single-threaded (no locks)
#>   DEFS="-DNAME ..."       extra build options, e.g.  make DEFS=-DHAT_TS_SEARCH_EXCLUSIVE
#>   NATIVE=1                -march=native shared library (NOT portable: SIGILL on older CPUs)
#>   SKIP_CHECK=1 | YES=1 | NO_INSTALL=1   skip the tools check | install without asking | only report
#>   WASM_MEM=native         true wasm64 browser build (no Safari)
# ---------------------------------------------------------------------------

# ---- your HAT-trie NG (provided by you, in this directory) -------------------------------------------------------------
# Keep these names: the per-language packages (Rust build.rs, Zig build.zig, Elixir Makefile, ...) refer to them.
BASE_SRC := nikolas_askitis_hat_trie_ng.c
BASE_HDR := nikolas_askitis_hat_trie_ng.h

NEEDS_SOURCES := $(filter-out clean clean-bindings distclean help,$(or $(MAKECMDGOALS),all))
ifneq ($(NEEDS_SOURCES),)
ifeq ($(and $(wildcard $(BASE_SRC)),$(wildcard $(BASE_HDR))),)
$(info )
$(info Cannot find $(BASE_SRC) and $(BASE_HDR) in this directory.)
$(info Copy your HAT-trie NG files next to this Makefile, then run make again.)
$(info )
$(error missing HAT-trie NG sources)
endif
endif

# ---- build mode: thread-safe (default) or single-threaded ---------------------------------------------------------
# `make` / `make all` / `make bindings` ask, then remember the answer in build/.threading so later targets
# (test-bindings, bench, ...) use the same mode. THREADING=safe|single on the command line skips the question.
THREADING ?=
ifeq ($(THREADING),)
  THREADING := $(strip $(shell cat build/.threading 2>/dev/null))
endif
ifeq ($(THREADING),)
  THREADING := safe
endif
ifeq ($(filter $(THREADING),safe single),)
  $(error THREADING must be 'safe' or 'single', not '$(THREADING)')
endif

# ---- compile-time options ---------------------------------------------------------------------------------------
#   -DHAT_TRIE_BASE_HEADER   which HAT-trie NG header the wrapper sits on (on by default: the _ng header above)
#   -DHAT_CAPI_SINGLE_THREADED   added automatically when THREADING=single
#   DEFS="-DHAT_TS_SEARCH_EXCLUSIVE ..."   anything else you ask for
# The same options are also written into capi/hat_trie_config.h, which is what carries them into the packages that
# compile the C sources themselves (Go, Rust, Zig, Elixir, R, MATLAB, PHP).
DEFS ?=
USER_DEFINES := $(patsubst -D%,%,$(filter -D%,$(DEFS)))
HAT_DEFS := -DHAT_TRIE_BASE_HEADER='"$(BASE_HDR)"' $(if $(filter single,$(THREADING)),-DHAT_CAPI_SINGLE_THREADED) $(DEFS)
CONFIG_H := capi/hat_trie_config.h

export HAT_BASE_SRC := $(BASE_SRC)
export HAT_BASE_HDR := $(BASE_HDR)
export HAT_THREADING := $(THREADING)
# -march=native (NATIVE=1): used for the shared library, the Python and Node extensions, and the C baseline of make bench
export HAT_NATIVE_FLAGS := $(if $(NATIVE),$(CNATIVE_FLAG))

MODE_NAME := $(if $(filter single,$(THREADING)),single-threaded,thread-safe)

WASM_MEM   ?= lowered
LIB_NAME   := hat_trie
BUILD_DIR  := build
LIB_SRCS   := capi/hat_trie_capi.c capi/hat_trie_ts.c $(BASE_SRC)
LIB_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(LIB_SRCS))
LIB_HDRS   := $(BASE_HDR) capi/hat_trie_capi.h capi/hat_trie_ts.h capi/hat_trie_options.h $(CONFIG_H)
LIB_CFLAGS := $(CFLAGS) -pthread -fPIC -fvisibility=hidden -I. -Icapi $(HAT_DEFS) $(if $(NATIVE),$(CNATIVE_FLAG))

ifeq ($(UNAME_S), Darwin)
    SO_EXT       := dylib
    SHARED_FLAGS := -pthread -dynamiclib -install_name @rpath/lib$(LIB_NAME).dylib
else
    SO_EXT       := so
    SHARED_FLAGS := -pthread -shared -Wl,-soname,lib$(LIB_NAME).so
endif
SHARED_LIB := $(BUILD_DIR)/lib$(LIB_NAME).$(SO_EXT)
STATIC_LIB := $(BUILD_DIR)/lib$(LIB_NAME).a

# C sources shipped inside the source-built packages (Go cgo, Rust cc crate, Zig, Elixir, R, MATLAB)
C_SHIP := capi/hat_trie_capi.h capi/hat_trie_capi.c capi/hat_trie_ts.h capi/hat_trie_ts.c capi/hat_trie_options.h $(CONFIG_H) $(BASE_HDR) $(BASE_SRC)

.DEFAULT_GOAL := all

help:
	@sed -n 's/^#> \{0,1\}//p' $(firstword $(MAKEFILE_LIST))

# capi/hat_trie_config.h: rewritten only when the options change (see scripts/write_config.sh), so the objects that
# depend on it are rebuilt exactly when you switch mode or change DEFS.
$(CONFIG_H): FORCE
	@./scripts/write_config.sh $@ $(THREADING) $(BASE_HDR) $(USER_DEFINES)

FORCE:

lib: $(SHARED_LIB) $(STATIC_LIB)

$(BUILD_DIR)/%.o: %.c $(LIB_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(LIB_CFLAGS) -c $< -o $@

$(SHARED_LIB): $(LIB_OBJS)
	$(CC) $(SHARED_FLAGS) -o $@ $^

$(STATIC_LIB): $(LIB_OBJS)
	ar rcs $@ $^

# ---------------------------------------------------------------------------------------------------------------
# One-command setup. `make all` does everything; the other targets run one step so you can repeat it later.
#   SKIP_CHECK=1   skips the toolchain check (which offers to install whatever is missing)
# ---------------------------------------------------------------------------------------------------------------
check-tools:
	@[ -n "$(SKIP_CHECK)" ] || ./scripts/check_toolchains.sh

check-tools-wasm:
	@[ -n "$(SKIP_CHECK)" ] || ./scripts/check_toolchains.sh wasm

# Asks thread-safe or single-threaded (unless THREADING=... was given) and records the answer in build/.threading.
choose-threading:
	@./scripts/threading_mode.sh choose

stage: lib
	@echo "Building $(MODE_NAME) bindings."
	@./scripts/stage_bindings.sh "$(SHARED_LIB)" $(C_SHIP)

# make bindings: check the tools (offer to install them) -> ask thread-safe or single-threaded -> build the library
# and native extensions, stage every package, build the browser module. The steps after the question run in a fresh
# make so they pick up the answer.
bindings:
	@$(MAKE) --no-print-directory check-tools
	@$(MAKE) --no-print-directory choose-threading
	@$(MAKE) --no-print-directory build-bindings

# (internal) the build itself, after the tools check and the question. A failed browser build does not stop the others.
build-bindings: stage
	@$(MAKE) --no-print-directory SKIP_CHECK=1 wasm || echo "NOTE: the browser (WebAssembly) build did not finish; every other binding is unaffected (see above)."
	@./scripts/threading_mode.sh banner

# WebAssembly: see scripts/build_wasm.sh. WASM_MEM=native builds true wasm64 (no Safari). Always single-threaded.
wasm: check-tools-wasm $(CONFIG_H)
	@WASM_MEM=$(WASM_MEM) ./scripts/build_wasm.sh
	@./scripts/link_examples.sh

test-wasm: wasm
	node tests/test_web.mjs

test-bindings: check-tools stage
	@SKIP_CHECK=1 ./scripts/test_bindings.sh

test-examples: check-tools stage
	@./scripts/test_examples.sh

test-samples: test-examples

# Concurrency: many threads share one handle through the hat_* C API (the layer every binding goes through).
# Only meaningful for the thread-safe build: the single-threaded build has no locks, so it is skipped there.
THREAD_CFLAGS := -O2 -g -std=c11 -Wall -Wextra -pthread -I. -Icapi $(HAT_DEFS) $(EXTRA)
$(BUILD_DIR)/test_threads: tests/test_threads.c $(LIB_SRCS) $(LIB_HDRS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(THREAD_CFLAGS) tests/test_threads.c $(LIB_SRCS) -o $@

$(BUILD_DIR)/test_threads_tsan: tests/test_threads.c $(LIB_SRCS) $(LIB_HDRS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(THREAD_CFLAGS) -O1 -fsanitize=thread tests/test_threads.c $(LIB_SRCS) -o $@

ifeq ($(THREADING),single)
test-threads test-threads-tsan:
	@echo "skip   $@: this is the single-threaded build (no locks), so a multi-threaded test does not apply."
	@echo "       To run it, use the thread-safe build:  make THREADING=safe $@"
else
test-threads: $(BUILD_DIR)/test_threads
	$(BUILD_DIR)/test_threads

test-threads-tsan: $(BUILD_DIR)/test_threads_tsan
	$(BUILD_DIR)/test_threads_tsan
endif

test:
	@$(MAKE) --no-print-directory test-threads
	@$(MAKE) --no-print-directory test-bindings
	@$(MAKE) --no-print-directory SKIP_CHECK=1 test-examples

# make all: tools -> question -> build everything -> test every binding -> run every example
all:
	@$(MAKE) --no-print-directory bindings
	@$(MAKE) --no-print-directory run-all-tests

# (internal) every test and example, in a fresh make so it sees the mode that was just chosen
run-all-tests: test-threads
	@SKIP_CHECK=1 ./scripts/test_bindings.sh
	@./scripts/test_examples.sh
	@echo
	@echo "All $(MODE_NAME) bindings are built and tested. Start with example-bindings/ (one hello-world per language)."

bench: check-core stage
	@CORE="$(CORE)" ./scripts/run_benchmarks.sh

# CORE=4 make bench pins the benchmarks to CPU core 4: reject a typo before the (slow) build starts
check-core:
	@[ -z "$(CORE)" ] || echo "$(CORE)" | grep -Eq '^[0-9]+([,-][0-9]+)*$$' \
	  || { echo "error: CORE must be a CPU number such as CORE=4 (or a list/range: CORE=4,5 or CORE=2-3), not '$(CORE)'" >&2; exit 1; }

clean:
	rm -rf $(BUILD_DIR) $(CONFIG_H)

clean-bindings:
	@./scripts/stage_bindings.sh --clean

# also removes ./.tools (the Zig and Emscripten installs made by check_toolchains.sh)
distclean: clean clean-bindings
	rm -rf .tools

.PHONY: all help lib FORCE check-core choose-threading build-bindings run-all-tests test-threads test-threads-tsan stage check-tools check-tools-wasm bindings wasm test-wasm test-bindings test-examples test-samples test bench clean clean-bindings distclean
