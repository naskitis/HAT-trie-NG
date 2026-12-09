/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_options.h
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * This file is part of HAT-trie NG.
 *
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 */

/*
 * hat_trie_options.h - build options shared by hat_trie_capi.c and hat_trie_ts.{h,c}.
 *
 * `make` writes the options you chose (thread-safe or single-threaded, any DEFS=-D... flags) into
 * hat_trie_config.h next to this file, and every package that ships these sources gets a copy, so the choice
 * travels with the code. If that file does not exist (you compiled by hand) the defaults below apply:
 * a thread-safe build on top of nikolas_askitis_hat_trie_ng.h.
 *
 * Options (all are plain -D flags if you compile by hand, e.g.  cc -DHAT_CAPI_SINGLE_THREADED ...):
 *   HAT_CAPI_SINGLE_THREADED   no locks at all; a handle must never be used by two threads at once
 *   HAT_TS_PORTABLE_LOCK       use the mutex/condvar lock even on glibc (the default there is pthread_rwlock_t)
 *   HAT_TS_SEARCH_EXCLUSIVE    searches (and get_stats/version) take the exclusive lock (only if search ever modifies the trie)
 *   HAT_TS_UPDATE_SHARED       update takes the shared lock (only if payload load/store is atomic and aligned)
 *   HAT_TRIE_BASE_HEADER       the HAT-trie NG header to include, as a quoted string (default below)
 */
#ifndef HAT_TRIE_OPTIONS_H
#define HAT_TRIE_OPTIONS_H

#if defined(__has_include)
#  if __has_include("hat_trie_config.h")
#    include "hat_trie_config.h"
#  endif
#endif

#ifndef HAT_TRIE_BASE_HEADER
#define HAT_TRIE_BASE_HEADER "nikolas_askitis_hat_trie_ng.h"
#endif

#endif /* HAT_TRIE_OPTIONS_H */
