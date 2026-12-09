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

# 1. Detect Operating System
UNAME_S := $(shell uname -s)

# 2. Compiler and Flags
AR ?= ar
RANLIB ?= ranlib
CFLAGS := -O3 -std=c11 -Wall -Wextra
CPPFLAGS :=
CNATIVE_FLAG :=

ifeq ($(UNAME_S), Linux)
    CC := gcc
    CNATIVE_FLAG := -march=native

    # Install GNU Libtool if necessary
    ifeq ($(shell command -v libtool 2>/dev/null),)
        $(info Installing GNU Libtool...)
        $(shell sudo apt-get install -y libtool libtool-bin)
    endif

    LIBTOOL := $(shell command -v libtool 2>/dev/null)
endif

ifeq ($(UNAME_S), Darwin)
    CC := cc
    CNATIVE_FLAG := -mcpu=native
    LIBTOOL := $(shell command -v glibtool 2>/dev/null)

	ifeq ($(LIBTOOL),)
        $(error GNU Libtool not found. Install using: brew install libtool)
    endif
endif

# 3. Directories
BUILD_DIR := build
LIB_DIR   := lib

# 4. Library Files
LIB := $(LIB_DIR)/lib_nikolas_askitis_hat_trie_ng.a
OBJ := $(BUILD_DIR)/nikolas_askitis_hat_trie_ng.o
LO  := $(BUILD_DIR)/nikolas_askitis_hat_trie_ng.lo

# 5. Original Executable Builds
compile_only:
	$(CC) $(CFLAGS) $(CNATIVE_FLAG) -o nikolas_askitis_hat_trie_ng_native hat_trie_ng_main.c nikolas_askitis_hat_trie_ng.c
	$(CC) $(CFLAGS) -o nikolas_askitis_hat_trie_ng hat_trie_ng_main.c nikolas_askitis_hat_trie_ng.c
	$(CC) $(CFLAGS) -DART_USE_MALLOC -o art_inmem_malloc art_inmem.c
	$(CC) $(CFLAGS) -o art_inmem_arena art_inmem.c

# 6. Default Target
all: $(LIB) $(LO) compile_only

# 7. Create Directories
$(BUILD_DIR) $(LIB_DIR):
	mkdir -p $@

# 8. Compile Object File
$(OBJ): nikolas_askitis_hat_trie_ng.c | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# 9. Generate Static Library
$(LIB): $(OBJ) | $(LIB_DIR)
	ar rcs $@ $^
	ranlib $@

# 10. Generate Libtool Object (.lo)
$(LO): nikolas_askitis_hat_trie_ng.c | $(BUILD_DIR)
	@test -n "$(LIBTOOL)" || { echo "GNU Libtool not installed"; exit 1; }
	$(LIBTOOL) --mode=compile $(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# 11. Clean
clean:
	rm -rf $(BUILD_DIR) $(LIB_DIR)
	rm -f nikolas_askitis_hat_trie_ng nikolas_askitis_hat_trie_ng_native art_inmem_malloc art_inmem_arena

.PHONY: all clean compile_all
