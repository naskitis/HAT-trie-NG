#
# Project: HAT-trie NG
# Version: 1.0
# File:    example.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""HAT-trie NG hello world (Python).

Copy into your own project:  bindings/python/hat_trie/   (the whole folder; it contains libhat_trie.so)
Put it next to your script or on PYTHONPATH. Here `make bindings` links it as ./hat_trie.

Run:  python3 example.py
"""
from hat_trie import HAT_trie

ds = HAT_trie(2048, 16384)        # HAT_trie_init(hash_slots, bucket_size_lim); HAT_trie() uses the defaults

print("insert apple        ->", ds.insert("apple", 1))     # True: new key, payload 1
print("insert apple again  ->", ds.insert("apple", 9))     # False: already there, payload unchanged
print("search apple        ->", ds.search("apple"))        # 1
print("search pear         ->", ds.search("pear"))         # None: not found
print("update apple        ->", ds.update("apple", 2))     # True
print("search apple        ->", ds.search("apple"))        # 2
print("remove apple        ->", ds.remove("apple"))        # True
print("search apple        ->", ds.search("apple"))        # None
print("destroy (max depth) ->", ds.destroy())              # frees the trie; `with HAT_trie() as ds:` does this for you
