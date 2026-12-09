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

# Builds priv/hat_trie_nif.so from c_src/ (the C sources are staged here by `make bindings` at the repo root).
ERTS_INCLUDE_DIR ?= $(shell erl -noshell -eval 'io:format("~s/erts-~s/include", [code:root_dir(), erlang:system_info(version)]), halt().')
CC ?= cc
CFLAGS ?= -O3
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S), Darwin)
  LDFLAGS += -dynamiclib -undefined dynamic_lookup
else
  LDFLAGS += -shared
endif
SRCS := c_src/hat_trie_nif.c c_src/hat_trie_capi.c c_src/hat_trie_ts.c c_src/nikolas_askitis_hat_trie_ng.c

priv/hat_trie_nif.so: $(SRCS) $(wildcard c_src/*.h)
	@mkdir -p priv
	$(CC) $(CFLAGS) -std=c11 -pthread -fPIC -fvisibility=hidden -I$(ERTS_INCLUDE_DIR) -Ic_src $(LDFLAGS) -o $@ $(SRCS)

clean:
	rm -f priv/hat_trie_nif.so
.PHONY: clean
