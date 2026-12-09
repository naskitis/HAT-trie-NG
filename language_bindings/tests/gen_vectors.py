#!/usr/bin/env python3
#
# Project: HAT-trie NG
# Version: 1.0
# File:    gen_vectors.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""Generates tests/vectors.tsv - the single conformance suite every binding runs.
Columns: op <TAB> key_hex <TAB> arg <TAB> expect
  insert/update: arg=value   expect=1|0|err
  remove:        arg=-       expect=1|0
  search:        arg=-       expect=0 | 1:<value>
"""
import pathlib
V = [
 ("search", b"foo", "-", "0"),
 ("insert", b"foo", "1", "1"),
 ("insert", b"foo", "2", "0"),            # duplicate insert is a no-op
 ("search", b"foo", "-", "1:1"),
 ("update", b"foo", "7", "1"),
 ("search", b"foo", "-", "1:7"),
 ("update", b"nope", "7", "0"),
 ("insert", b"foobar", "0", "1"),         # value 0 must round-trip
 ("search", b"foobar", "-", "1:0"),
 ("search", b"fo", "-", "0"),             # prefix is not a key
 ("insert", "h\u00e9llo w\u00f6rld \u2603".encode(), "3", "1"),   # UTF-8
 ("search", "h\u00e9llo w\u00f6rld \u2603".encode(), "-", "1:3"),
 ("search", b"a", "-", "0"),
 ("search", b"", "-", "0"),               # empty key
 ("insert", b"", "8", "1"),
 ("search", b"", "-", "1:8"),
 ("update", b"", "81", "1"),
 ("search", b"", "-", "1:81"),
 ("remove", b"", "-", "1"),
 ("search", b"", "-", "0"),
 ("insert", b"\xff\xfe\x01", "5", "1"),   # non-UTF-8 bytes
 ("search", b"\xff\xfe\x01", "-", "1:5"),
 ("insert", b"v2", "2", "1"),
 ("search", b"v2", "-", "1:2"),
 ("insert", b"v3", "3", "1"),
 ("search", b"v3", "-", "1:3"),
 ("insert", b"v4294967296", str(2**32), "1"),
 ("search", b"v4294967296", "-", "1:%d" % 2**32),
 ("insert", b"v2p62", str(2**62), "1"),
 ("search", b"v2p62", "-", "1:%d" % 2**62),
 ("insert", b"vmax", str(2**63 - 1), "1"),
 ("search", b"vmax", "-", "1:%d" % (2**63 - 1)),
 ("insert", b"x" * 1000, "9", "1"),       # long key
 ("search", b"x" * 1000, "-", "1:9"),
 ("insert", b"y" * 32767, "10", "1"),     # max length
 ("search", b"y" * 32767, "-", "1:10"),
 ("insert", b"z" * 32768, "11", "err"),  # too long
 ("remove", b"foo", "-", "1"),
 ("remove", b"foo", "-", "0"),
 ("search", b"foo", "-", "0"),
 ("search", b"foobar", "-", "1:0"),       # neighbours survive a remove
]
# an empty key is written as an empty key_hex field
out = ["# op\tkey_hex\targ\texpect"] + ["\t".join((op, k.hex(), a, e)) for op, k, a, e in V]
pathlib.Path(__file__).with_name("vectors.tsv").write_text("\n".join(out) + "\n")
print(len(V), "vectors")
