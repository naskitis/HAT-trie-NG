#
# Project: HAT-trie NG
# Version: 1.0
# File:    _compat.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

"""Payload helpers shared by the native extension and the ctypes fallback."""
import ctypes as C
import sys

MAX_KEY_LEN = 32767


def payload_word(p):
    """Turns a payload into the 64-bit word the trie stores. Accepts an int (any value 0..2**64-1, including
    a raw address), None (NULL), bytes/str of at most 8 bytes (an 8-byte string, zero-padded), a
    ctypes pointer / array / c_void_p (its address)."""
    if p is None:
        return 0
    if isinstance(p, int):
        v = p
    elif isinstance(p, (str, bytes, bytearray, memoryview)):
        b = p.encode("utf-8") if isinstance(p, str) else bytes(p)
        if len(b) > 8:
            raise ValueError("an 8-byte string payload may be at most 8 bytes")
        return int.from_bytes(b.ljust(8, b"\0"), sys.byteorder)
    else:
        try:
            return C.cast(p, C.c_void_p).value or 0
        except (TypeError, C.ArgumentError):
            raise TypeError("payload must be int, None, bytes/str (<= 8 bytes) or a ctypes pointer") from None
    if not 0 <= v < 1 << 64:
        raise ValueError("payload must fit in an unsigned 64-bit integer")
    return v


def payload_to_bytes(p):
    """The 8 bytes of a payload as stored in memory (native byte order); strip b"\0" for a short string."""
    return p.to_bytes(8, sys.byteorder)


def payload_to_pointer(p):
    """A payload as a ctypes.c_void_p; use ctypes.string_at / ctypes.cast to dereference it. The memory
    is yours to manage and keep alive."""
    return C.c_void_p(p)


