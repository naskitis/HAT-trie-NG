//
// Project: HAT-trie NG
// Version: 1.0
// File:    hat_trie.go
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

// Package hat_trie is a HAT-trie NG dictionary mapping byte-slice keys (up to MaxKeyLen
// bytes, empty allowed) to 8-byte Payload words. The C sources are compiled in by cgo, so there is no
// shared library to ship. In the default thread-safe build a HAT_trie is safe for concurrent use by multiple goroutines
// (searches run in parallel; insert, update, remove and Destroy are exclusive); a single-threaded build
// (make THREADING=single) has no locks and must not be shared between goroutines. Do not call Destroy while other goroutines may still be
// using the trie.
//
//	ds, err := hat_trie.HAT_trie_init(0, 0)
//	ds.Insert([]byte("foo"), 1)
//	payload, found, _ := ds.Search([]byte("foo"))
//	ds.Insert([]byte("name"), hat_trie.Payload_from_string("12345678")) // see Payload
//	ds.Destroy()
package hat_trie

/*
#cgo CFLAGS: -O3 -std=c11 -pthread
#cgo LDFLAGS: -pthread
#include "hat_trie_capi.h"
*/
import "C"

import (
	"encoding/binary"
	"errors"
	"runtime"
	"unsafe"
)

const MaxKeyLen = C.HAT_MAX_KEY_LEN

var (
	ErrKeyTooLong     = errors.New("HAT_trie: key too long")
	ErrInvalidKey     = errors.New("HAT_trie: invalid argument")
	ErrDestroyed      = errors.New("HAT_trie: trie is destroyed")
	ErrPayloadTooLong = errors.New("HAT_trie: an 8-byte string payload may be at most 8 bytes")
)

type HAT_trie struct{ h *C.hat_trie }

// Payload is the 8-byte word stored after each key. The library never interprets it, so it can be an
// integer (Payload(42)), an 8-byte string, or a pointer to memory you manage. Convert with the helpers.
// A pointer payload must refer to memory that stays valid and is not moved or collected by Go (C memory, or
// a Go object you keep reachable and pinned): the Go GC cannot see pointers stored inside the trie.
type Payload uint64

func Payload_from_pointer(p unsafe.Pointer) Payload { return Payload(uintptr(p)) }

// Payload_from_bytes stores the 8 bytes exactly as they are in memory (native byte order).
func Payload_from_bytes(b [8]byte) Payload { return Payload(binary.NativeEndian.Uint64(b[:])) }

// Payload_from_string packs a string of at most 8 bytes, zero-padded.
func Payload_from_string(s string) (Payload, error) {
	if len(s) > 8 {
		return 0, ErrPayloadTooLong
	}
	var b [8]byte
	copy(b[:], s)
	return Payload_from_bytes(b), nil
}

func (p Payload) Pointer() unsafe.Pointer { return *(*unsafe.Pointer)(unsafe.Pointer(&p)) }

func (p Payload) Bytes() [8]byte {
	var b [8]byte
	binary.NativeEndian.PutUint64(b[:], uint64(p))
	return b
}

// HAT_trie_init creates a trie. Pass 0 for either argument to use the library default (512 / 8192).
func HAT_trie_init(hash_slots, bucket_size_lim uint32) (*HAT_trie, error) {
	h := C.hat_new(C.uint32_t(hash_slots), C.uint32_t(bucket_size_lim))
	if h == nil {
		return nil, errors.New("HAT_trie_init failed: hash_slots / bucket_size_lim out of range")
	}
	ds := &HAT_trie{h: h}
	runtime.SetFinalizer(ds, (*HAT_trie).Destroy)
	return ds, nil
}

func check(rc C.int) (int, error) {
	switch {
	case rc >= 0:
		return int(rc), nil
	case rc == C.HAT_ENOMEM:
		return 0, errors.New("HAT_trie: out of memory")
	case rc == C.HAT_ETOOLONG:
		return 0, ErrKeyTooLong
	}
	return 0, ErrInvalidKey
}

// keyPtr is the address of the key's first byte. The trie takes (pointer, length), so the slice is passed as it is:
// no copy and no terminator. An empty key has no address (nil); the C shim substitutes a valid one.
func keyPtr(k []byte) *C.uint8_t {
	if len(k) == 0 {
		return nil
	}
	return (*C.uint8_t)(unsafe.Pointer(&k[0]))
}

// Insert reports whether the key was new (an existing key keeps its payload).
func (ds *HAT_trie) Insert(key []byte, payload Payload) (bool, error) {
	if ds.h == nil {
		return false, ErrDestroyed
	}
	n, err := check(C.hat_insert(ds.h, keyPtr(key), C.size_t(len(key)), C.uint64_t(payload)))
	runtime.KeepAlive(ds) // the finalizer must not free the trie while the C call is running
	return n == 1, err
}

// Update reports whether the key existed.
func (ds *HAT_trie) Update(key []byte, payload Payload) (bool, error) {
	if ds.h == nil {
		return false, ErrDestroyed
	}
	n, err := check(C.hat_update(ds.h, keyPtr(key), C.size_t(len(key)), C.uint64_t(payload)))
	runtime.KeepAlive(ds)
	return n == 1, err
}

// Remove reports whether the key existed.
func (ds *HAT_trie) Remove(key []byte) (bool, error) {
	if ds.h == nil {
		return false, ErrDestroyed
	}
	n, err := check(C.hat_remove(ds.h, keyPtr(key), C.size_t(len(key))))
	runtime.KeepAlive(ds)
	return n == 1, err
}

// Search returns the payload and whether the key was found.
func (ds *HAT_trie) Search(key []byte) (Payload, bool, error) {
	if ds.h == nil {
		return 0, false, ErrDestroyed
	}
	var out C.uint64_t
	n, err := check(C.hat_search(ds.h, keyPtr(key), C.size_t(len(key)), &out))
	runtime.KeepAlive(ds)
	return Payload(out), n == 1, err
}

// Stat_report mirrors the C stat_report (max_trie_depth is returned by Destroy).
type Stat_report struct {
	Trie_size, Trie_pack_capacity, Hash_slots, Bucket_size_lim, Num_buckets, Num_tries, Max_trie_depth uint64
	Allocator, SIMD_details                                                                          string
}

func (ds *HAT_trie) Get_stats() (Stat_report, error) {
	if ds.h == nil {
		return Stat_report{}, ErrDestroyed
	}
	var s C.hat_stats
	_, err := check(C.hat_get_stats(ds.h, &s))
	runtime.KeepAlive(ds)
	if err != nil {
		return Stat_report{}, err
	}
	return Stat_report{
		Trie_size: uint64(s.trie_size), Trie_pack_capacity: uint64(s.trie_pack_capacity), Hash_slots: uint64(s.hash_slots),
		Bucket_size_lim: uint64(s.bucket_size_lim), Num_buckets: uint64(s.num_buckets), Num_tries: uint64(s.num_tries),
		Max_trie_depth: uint64(s.max_trie_depth),
		Allocator: C.GoString(&s.allocator[0]), SIMD_details: C.GoString(&s.SIMD_details[0]),
	}, nil
}

func (ds *HAT_trie) Version() string {
	if ds.h == nil {
		return ""
	}
	buf := make([]byte, 4096)
	n := C.hat_version(ds.h, (*C.char)(unsafe.Pointer(&buf[0])), C.size_t(len(buf)))
	runtime.KeepAlive(ds)
	if int(n) >= len(buf) {
		n = C.size_t(len(buf) - 1)
	}
	return string(buf[:n])
}

// Destroy frees the trie and returns its max trie depth. Safe to call more than once (0 after the first).
func (ds *HAT_trie) Destroy() uint64 {
	var depth uint64
	if ds.h != nil {
		depth = uint64(C.hat_free(ds.h))
		ds.h = nil
	}
	runtime.SetFinalizer(ds, nil)
	return depth
}
