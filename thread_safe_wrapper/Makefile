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
# Thread-safe wrapper for HAT-trie NG (no .a needed: compiles the base .c directly).
# Works on Linux (glibc rwlock) and macOS (portable mutex/condvar lock).
#
#   make links                      # symlink the parent repo .c/.h into this directory
#   make                            # build the wrapper object
#   make test                       # TSan stress test
#   make test-plain                 # same test, no sanitizer
#   make test EXTRA=-DHAT_TS_PORTABLE_LOCK      # force the mutex/condvar lock on Linux
#   make test EXTRA=-DHAT_TS_SEARCH_EXCLUSIVE   # only if search ever mutates the trie
#
# EXTRA only affects what is compiled in that invocation: run `make clean` before
# `make` if you change it. The test targets always rebuild from source.
#
# Override HAT_NAME / HAT_DIR if your file names or layout differ.
HAT_DIR  ?= ..
HAT_NAME ?= nikolas_askitis_hat_trie_ng
HAT_SRC  := $(HAT_NAME).c
HAT_HDR  := $(HAT_NAME).h
TS_NAME  := $(HAT_NAME)_ts
TS_SRC   := $(TS_NAME).c
TS_HDR   := $(TS_NAME).h
TS_OBJ   := $(TS_NAME).o
CC       ?= cc
EXTRA    ?=
TSAN     ?= -fsanitize=thread
CFLAGS   ?= -O3 -std=gnu11 -Wall -Wextra
ALL_FLAGS = $(CFLAGS) -pthread -I. $(EXTRA)

all: $(TS_OBJ)

links:
	ln -sf $(HAT_DIR)/$(HAT_SRC) $(HAT_SRC)
	ln -sf $(HAT_DIR)/$(HAT_HDR) $(HAT_HDR)

$(HAT_SRC) $(HAT_HDR):
	@echo "missing $@ -- run: make links" >&2; exit 1

$(TS_OBJ): $(TS_SRC) $(TS_HDR) $(HAT_HDR)
	$(CC) $(ALL_FLAGS) -c $(TS_SRC) -o $@

test: test_ts.c $(TS_SRC) $(TS_HDR) $(HAT_SRC) $(HAT_HDR)
	$(CC) -O1 -g -std=gnu11 -Wall -Wextra -pthread $(TSAN) -I. $(EXTRA) test_ts.c $(TS_SRC) $(HAT_SRC) -o test_ts
	./test_ts

test-plain: test_ts.c $(TS_SRC) $(TS_HDR) $(HAT_SRC) $(HAT_HDR)
	$(CC) -O2 -std=gnu11 -Wall -Wextra -pthread -I. $(EXTRA) test_ts.c $(TS_SRC) $(HAT_SRC) -o test_ts_plain
	./test_ts_plain

clean:
	rm -f *.o test_ts test_ts_plain

.PHONY: all links test test-plain clean
