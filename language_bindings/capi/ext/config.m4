dnl
dnl Project: HAT-trie NG
dnl Version: 1.0
dnl File:    config.m4
dnl
dnl Copyright (C) 2026 Dr. Nikolas Askitis
dnl
dnl This file is part of HAT-trie NG.
dnl
dnl Licensed under the GNU General Public License
dnl version 3.0 only (GPL-3.0-only). See LICENSE for details.
dnl SPDX-License-Identifier: GPL-3.0-only
dnl

PHP_ARG_ENABLE([hat_trie], [whether to enable HAT-trie NG support], [AS_HELP_STRING([--enable-hat_trie], [Enable HAT-trie NG support])])
if test "$PHP_HAT_TRIE" != "no"; then
  AC_DEFINE(HAVE_HAT_TRIE, 1, [HAT-trie NG])
  PHP_NEW_EXTENSION(hat_trie, hat_trie_php.c hat_trie_capi.c hat_trie_ts.c nikolas_askitis_hat_trie_ng.c, $ext_shared,, -std=gnu11 -O3 -pthread)
  PHP_ADD_INCLUDE([$ext_srcdir])
fi
