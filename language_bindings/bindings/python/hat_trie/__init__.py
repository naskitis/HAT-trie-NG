#
# Project: HAT-trie NG
# Version: 1.0
# File:    __init__.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""HAT-trie NG: fast string -> 8-byte payload dictionary. Import and use; no ctypes boilerplate required.

    from hat_trie import HAT_trie
    with HAT_trie() as ds:
        ds.insert("foo", 1)
        ds.search("foo")      # 1   (None if absent)
        ds.insert("name", b"12345678")            # an 8-byte string payload
        ds.insert("blk", ctypes.addressof(buf))   # or a pointer to memory you manage

BACKEND is "extension" (a CPython extension compiled into hat_trie/_ext*.so: fastest) or "ctypes" (fallback that
only needs libhat_trie.so). `make bindings` builds the extension when the Python headers (python3-dev) are present.
"""
import os

from ._compat import MAX_KEY_LEN, payload_to_bytes, payload_to_pointer

try:
    if os.environ.get("HAT_TRIE_BACKEND") == "ctypes":   # force the fallback (used by the tests)
        raise ImportError
    from ._ext import HAT_trie
    BACKEND = "extension"
except ImportError:
    from ._core import HAT_trie
    BACKEND = "ctypes"

__all__ = ["HAT_trie", "MAX_KEY_LEN", "BACKEND", "payload_to_bytes", "payload_to_pointer"]
