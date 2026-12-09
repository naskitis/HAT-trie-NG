#
# Project: HAT-trie NG
# Version: 1.0
# File:    _core.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

import ctypes as C
import os
import sys
from pathlib import Path

MAX_KEY_LEN = 32767
_ABI = 1

_U64_FIELDS = ("trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets", "num_tries", "max_trie_depth")


class _Stats(C.Structure):
    _fields_ = [(n, C.c_uint64) for n in _U64_FIELDS] + [("allocator", C.c_char * 64), ("SIMD_details", C.c_char * 128)]


def _load():
    ext = {"darwin": "dylib", "win32": "dll"}.get(sys.platform, "so")
    path = os.environ.get("HAT_TRIE_LIB") or str(Path(__file__).with_name(f"libhat_trie.{ext}"))
    lib = C.CDLL(path)
    lib.hat_abi_version.restype = C.c_uint32
    if lib.hat_abi_version() != _ABI:
        raise ImportError(f"{path}: ABI {lib.hat_abi_version()} != expected {_ABI}")

    lib.hat_new.argtypes, lib.hat_new.restype = [C.c_uint32, C.c_uint32], C.c_void_p
    lib.hat_free.argtypes, lib.hat_free.restype = [C.c_void_p], C.c_uint64
    for n in ("hat_insert", "hat_update"):
        f = getattr(lib, n)
        f.argtypes, f.restype = [C.c_void_p, C.c_char_p, C.c_size_t, C.c_uint64], C.c_int
    lib.hat_remove.argtypes, lib.hat_remove.restype = [C.c_void_p, C.c_char_p, C.c_size_t], C.c_int
    lib.hat_search.argtypes = [C.c_void_p, C.c_char_p, C.c_size_t, C.POINTER(C.c_uint64)]
    lib.hat_search.restype = C.c_int
    lib.hat_get_stats.argtypes, lib.hat_get_stats.restype = [C.c_void_p, C.POINTER(_Stats)], C.c_int
    lib.hat_version.argtypes, lib.hat_version.restype = [C.c_void_p, C.c_char_p, C.c_size_t], C.c_size_t
    return lib


_lib = _load()


def _check(rc):
    if rc >= 0:
        return rc
    if rc == -1:
        raise MemoryError("HAT_trie: out of memory")
    if rc == -3:
        raise ValueError("HAT_trie: key longer than %d bytes" % MAX_KEY_LEN)
    raise ValueError("HAT_trie: invalid argument")


def _key(k):
    return k.encode("utf-8") if isinstance(k, str) else bytes(k)


from ._compat import payload_word as _val, payload_to_bytes, payload_to_pointer


class HAT_trie:
    """Dictionary of str/bytes keys (up to 32767 bytes, empty allowed) to 8-byte payloads
    (an int, an 8-byte string, or a pointer to caller-managed memory; see _val). In the thread-safe build (the default) it is safe to share between threads (the lock lives in the C layer; ctypes releases the GIL during each call). In a single-threaded build (make THREADING=single) do not share one between threads."""
    __slots__ = ("_h",)

    def __init__(self, hash_slots=0, bucket_size_lim=0):
        """HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit)."""
        self._h = _lib.hat_new(hash_slots, bucket_size_lim)
        if not self._h:
            raise ValueError("HAT_trie_init failed: hash_slots / bucket_size_lim out of range")

    def _handle(self):
        if not self._h:
            raise ValueError("HAT_trie is destroyed")
        return self._h

    def insert(self, key, payload=0):
        """HAT_trie_insert: True if the key was new, False if it already existed (payload unchanged)."""
        k = _key(key)
        return bool(_check(_lib.hat_insert(self._handle(), k, len(k), _val(payload))))

    def update(self, key, payload):
        """HAT_trie_update: True if the key existed and was updated."""
        k = _key(key)
        return bool(_check(_lib.hat_update(self._handle(), k, len(k), _val(payload))))

    def remove(self, key):
        """HAT_trie_remove: True if the key existed and was removed."""
        k = _key(key)
        return bool(_check(_lib.hat_remove(self._handle(), k, len(k))))

    def search(self, key):
        """HAT_trie_search: the stored payload as an int (0..2**64-1), or None. 0 is valid: test `is None`.
        Convert with payload_to_bytes() / payload_to_pointer() if you stored a string or a pointer."""
        k = _key(key)
        out = C.c_uint64()
        return out.value if _check(_lib.hat_search(self._handle(), k, len(k), C.byref(out))) else None

    def get_stats(self):
        """HAT_trie_get_stats: dict of the stat_report fields (max_trie_depth is returned by destroy())."""
        s = _Stats()
        _check(_lib.hat_get_stats(self._handle(), C.byref(s)))
        d = {n: getattr(s, n) for n in _U64_FIELDS}
        d["allocator"] = s.allocator.decode("utf-8", "replace")
        d["SIMD_details"] = s.SIMD_details.decode("utf-8", "replace")
        return d

    def version(self):
        """HAT_trie_version: the library's version string."""
        buf = C.create_string_buffer(4096)
        _lib.hat_version(self._handle(), buf, len(buf))
        return buf.value.decode("utf-8", "replace")

    def destroy(self):
        """HAT_trie_destroy: frees the trie and returns its max trie depth (None if already destroyed)."""
        h, self._h = self._h, None
        return _lib.hat_free(h) if h else None

    # dict-style sugar
    def __contains__(self, key): return self.search(key) is not None
    def __getitem__(self, key):
        v = self.search(key)
        if v is None: raise KeyError(key)
        return v
    def __setitem__(self, key, payload):
        if not self.insert(key, payload): self.update(key, payload)
    def __delitem__(self, key):
        if not self.remove(key): raise KeyError(key)

    def __enter__(self): return self
    def __exit__(self, *exc): self.destroy()
    def __del__(self):
        try: self.destroy()
        except Exception: pass
