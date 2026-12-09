<?php
//
// Project: HAT-trie NG
// Version: 1.0
// File:    HAT_trie.php
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

declare(strict_types=1);

// When the native extension is loaded (php -d extension=.../native/hat_trie_ext.so) it provides this class
// and everything below is skipped.
if (extension_loaded('hat_trie')) {
    return;
}

/**
 * Dictionary of string keys (<= 32767 bytes, empty allowed) to 8-byte payloads: a PHP int (the raw
 * 64-bit word; PHP ints are signed, so words >= 2**63 read back negative), a string of at most 8 bytes
 * (an 8-byte string, zero-padded) or an FFI\CData pointer to memory you manage. Requires ext-ffi.
 * The underlying C handle is thread-safe (readers/writers lock); do not call destroy() while another thread uses the object.
 *
 *
 *   require 'src/HAT_trie.php';
 *   $ds = new HAT_trie();
 *   $ds->insert("foo", 1);
 *   $ds->search("foo");   // 1, or null if absent
 */
final class HAT_trie
{
    public const MAX_KEY_LEN = 32767;
    private const ABI = 1;
    private const STAT_FIELDS = ['trie_size', 'trie_pack_capacity', 'hash_slots', 'bucket_size_lim', 'num_buckets', 'num_tries', 'max_trie_depth'];
    private const CDEF = <<<'C'
        typedef struct hat_trie hat_trie;
        typedef struct hat_stats {
            uint64_t trie_size, trie_pack_capacity, hash_slots, bucket_size_lim, num_buckets, num_tries, max_trie_depth;
            char allocator[64];
            char SIMD_details[128];
        } hat_stats;
        uint32_t hat_abi_version(void);
        hat_trie *hat_new(uint32_t hash_slots, uint32_t bucket_size_lim);
        uint64_t hat_free(hat_trie *t);
        int hat_insert(hat_trie *t, const char *key, size_t len, uint64_t value);
        int hat_update(hat_trie *t, const char *key, size_t len, uint64_t value);
        int hat_remove(hat_trie *t, const char *key, size_t len);
        int hat_search(hat_trie *t, const char *key, size_t len, uint64_t *out_value);
        int hat_get_stats(hat_trie *t, hat_stats *out);
        size_t hat_version(hat_trie *t, char *buf, size_t cap);
        C;

    private static ?\FFI $ffi = null;
    private ?object $h;
    private ?\FFI\CData $out = null;   // reused 8-byte out-parameter for search()

    private static function ffi(): \FFI
    {
        if (self::$ffi === null) {
            $ext = PHP_OS_FAMILY === 'Darwin' ? 'dylib' : (PHP_OS_FAMILY === 'Windows' ? 'dll' : 'so');
            $path = getenv('HAT_TRIE_LIB') ?: dirname(__DIR__) . "/native/libhat_trie.$ext";
            $ffi = \FFI::cdef(self::CDEF, $path);
            if ($ffi->hat_abi_version() !== self::ABI) {
                throw new \RuntimeException("$path: ABI mismatch");
            }
            self::$ffi = $ffi;
        }
        return self::$ffi;
    }

    /** HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit). */
    public function __construct(int $hash_slots = 0, int $bucket_size_lim = 0)
    {
        $this->h = self::ffi()->hat_new($hash_slots, $bucket_size_lim);
        if ($this->h === null) {
            throw new \InvalidArgumentException('HAT_trie_init failed: hash_slots / bucket_size_lim out of range');
        }
    }

    private function handle(): object
    {
        return $this->h ?? throw new \LogicException('HAT_trie is destroyed');
    }

    private static function check(int $rc): int
    {
        return match (true) {
            $rc >= 0 => $rc,
            $rc === -1 => throw new \RuntimeException('HAT_trie: out of memory'),
            $rc === -3 => throw new \LengthException('HAT_trie: key longer than ' . self::MAX_KEY_LEN . ' bytes'),
            default => throw new \InvalidArgumentException('HAT_trie: invalid argument'),
        };
    }

    /** Turns a payload (int | ?string | FFI\CData pointer | null) into the 64-bit word the trie stores. */
    private static function val(int|string|\FFI\CData|null $p): int
    {
        if ($p === null) {
            return 0;
        }
        if (is_int($p)) {
            return $p;
        }
        if (is_string($p)) {
            if (strlen($p) > 8) {
                throw new \LengthException('an 8-byte string payload may be at most 8 bytes');
            }
            return unpack(self::native64(), str_pad($p, 8, "\0"))[1];
        }
        // FFI\CData: a pointer contributes its value; an array/struct contributes the address of its memory.
        $ffi = self::ffi();
        $u = $ffi->new('uint64_t');
        if (\FFI::typeof($p)->getKind() === \FFI\CType::TYPE_POINTER) {
            \FFI::memcpy(\FFI::addr($u), \FFI::addr($p), 8);
            return $u->cdata;
        }
        return \FFI::cast('uintptr_t', \FFI::addr($p))->cdata;
    }

    private static function native64(): string
    {
        return pack('S', 1) === "\x01\x00" ? 'P1' : 'J1';
    }

    /** The 8 bytes of a payload as stored in memory (native byte order); rtrim("\0") for a short string. */
    public static function payload_to_bytes(int $payload): string
    {
        return pack(self::native64()[0], $payload);
    }

    /** A payload as an FFI void* (dereference with FFI::cast / FFI::string); the memory is yours to manage. */
    public static function payload_to_pointer(int $payload): \FFI\CData
    {
        $ffi = self::ffi();
        $u = $ffi->new('uint64_t');
        $u->cdata = $payload;
        $ptr = $ffi->new('void *');              // owns its own storage, unlike FFI::cast() over $u
        \FFI::memcpy(\FFI::addr($ptr), \FFI::addr($u), 8);
        return $ptr;
    }

    /** HAT_trie_insert: true if the key was new; false if it already existed (payload unchanged). */
    public function insert(string $key, int|string|\FFI\CData|null $payload = 0): bool
    {
        return self::check(self::ffi()->hat_insert($this->handle(), $key, strlen($key), self::val($payload))) === 1;
    }

    /** HAT_trie_update: true if the key existed and was updated. */
    public function update(string $key, int|string|\FFI\CData|null $payload): bool
    {
        return self::check(self::ffi()->hat_update($this->handle(), $key, strlen($key), self::val($payload))) === 1;
    }

    /** HAT_trie_remove: true if the key existed and was removed. */
    public function remove(string $key): bool
    {
        return self::check(self::ffi()->hat_remove($this->handle(), $key, strlen($key))) === 1;
    }

    /** HAT_trie_search: the stored payload word as an int, or null if absent (0 is valid: compare with === null). */
    public function search(string $key): ?int
    {
        $out = $this->out ??= self::ffi()->new('uint64_t[1]');
        $rc = self::check(self::ffi()->hat_search($this->handle(), $key, strlen($key), $out));
        return $rc === 1 ? $out[0] : null;
    }

    /** HAT_trie_get_stats: associative array of the stat_report fields (max_trie_depth is returned by destroy()). */
    public function get_stats(): array
    {
        $ffi = self::ffi();
        $st = $ffi->new('hat_stats');
        self::check($ffi->hat_get_stats($this->handle(), \FFI::addr($st)));
        $o = [];
        foreach (self::STAT_FIELDS as $f) {
            $o[$f] = $st->$f;
        }
        $o['allocator'] = \FFI::string($st->allocator);
        $o['SIMD_details'] = \FFI::string($st->SIMD_details);
        return $o;
    }

    public function version(): string
    {
        $ffi = self::ffi();
        $buf = $ffi->new('char[4096]');
        $ffi->hat_version($this->handle(), $buf, 4096);
        return \FFI::string($buf);
    }

    /** HAT_trie_destroy: returns the max trie depth (null if already destroyed). */
    public function destroy(): ?int
    {
        if ($this->h === null) {
            return null;
        }
        $depth = self::ffi()->hat_free($this->h);
        $this->h = null;
        return $depth;
    }

    public function __destruct()
    {
        $this->destroy();
    }
}
