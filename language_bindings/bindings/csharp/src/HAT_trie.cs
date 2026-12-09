//
// Project: HAT-trie NG
// Version: 1.0
// File:    HAT_trie.cs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

using System;
using System.Runtime.InteropServices;
using System.Text;

namespace HatTrie;

/// <summary>
/// HAT-trie NG dictionary: byte-string keys (up to <see cref="MaxKeyLen"/> bytes, empty allowed) to
/// 8-byte <see cref="Payload"/> words. Thread-safe: searches run in parallel, insert/update/remove are exclusive; do not call Dispose while other threads are still using the instance.
/// <code>
/// using var ds = new HAT_trie(2048, 16384);
/// ds.Insert("foo", 1);
/// if (ds.Search("foo", out Payload p)) { /* p.Bits == 1 */ }
/// </code>
/// </summary>
public sealed unsafe class HAT_trie : IDisposable
{
    public const int MaxKeyLen = 32767;
    private const int StatCount = 7, StrAllocator = StatCount * 8, StrSimd = StrAllocator + 64, StatsSize = StrSimd + 128;

    private IntPtr _h;
    private ulong _depth;

    /// <summary>HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit).</summary>
    public HAT_trie(uint hash_slots = 0, uint bucket_size_lim = 0)
    {
        _h = NativeMethods.hat_new(hash_slots, bucket_size_lim);
        if (_h == IntPtr.Zero) throw new ArgumentException("HAT_trie_init failed: hash_slots / bucket_size_lim out of range");
    }

    ~HAT_trie() { Destroy(); }

    private IntPtr Handle => _h != IntPtr.Zero ? _h : throw new ObjectDisposedException(nameof(HAT_trie));

    private static int Check(int rc)
    {
        if (rc >= 0) return rc;
        if (rc == -1) throw new OutOfMemoryException("HAT_trie: out of memory");
        if (rc == -3) throw new ArgumentException($"HAT_trie: key longer than {MaxKeyLen} bytes");
        throw new ArgumentException("HAT_trie: invalid argument");
    }

    /// <summary>HAT_trie_insert: true if the key was new; false if it already existed (payload unchanged).</summary>
    public bool Insert(ReadOnlySpan<byte> key, Payload payload)
    {
        int rc;
        fixed (byte* k = key) rc = NativeMethods.hat_insert(Handle, k, (nuint)key.Length, payload.Bits);
        GC.KeepAlive(this);   // the finalizer must not free the trie while the native call is running
        return Check(rc) == 1;
    }
    public bool Insert(string key, Payload payload) => Insert(Encoding.UTF8.GetBytes(key), payload);

    /// <summary>HAT_trie_update: true if the key existed and was updated.</summary>
    public bool Update(ReadOnlySpan<byte> key, Payload payload)
    {
        int rc;
        fixed (byte* k = key) rc = NativeMethods.hat_update(Handle, k, (nuint)key.Length, payload.Bits);
        GC.KeepAlive(this);
        return Check(rc) == 1;
    }
    public bool Update(string key, Payload payload) => Update(Encoding.UTF8.GetBytes(key), payload);

    /// <summary>HAT_trie_remove: true if the key existed and was removed.</summary>
    public bool Remove(ReadOnlySpan<byte> key)
    {
        int rc;
        fixed (byte* k = key) rc = NativeMethods.hat_remove(Handle, k, (nuint)key.Length);
        GC.KeepAlive(this);
        return Check(rc) == 1;
    }
    public bool Remove(string key) => Remove(Encoding.UTF8.GetBytes(key));

    /// <summary>HAT_trie_search: true and the payload word if the key exists.</summary>
    public bool Search(ReadOnlySpan<byte> key, out Payload payload)
    {
        ulong v = 0;
        int rc;
        fixed (byte* k = key) rc = NativeMethods.hat_search(Handle, k, (nuint)key.Length, &v);
        GC.KeepAlive(this);
        Check(rc);
        payload = new Payload(v);
        return rc == 1;
    }
    public bool Search(string key, out Payload payload) => Search(Encoding.UTF8.GetBytes(key), out payload);

    /// <summary>HAT_trie_get_stats (max_trie_depth is also returned by Destroy()).</summary>
    public Stat_report Get_stats()
    {
        byte* buf = stackalloc byte[StatsSize];
        int rc = NativeMethods.hat_get_stats(Handle, buf);
        GC.KeepAlive(this);
        Check(rc);
        ulong V(int i) => *(ulong*)(buf + i * 8);
        string S(int off, int cap) => Marshal.PtrToStringUTF8((IntPtr)(buf + off), Math.Min(cap, new ReadOnlySpan<byte>(buf + off, cap).IndexOf((byte)0) is var z and >= 0 ? z : cap)) ?? "";
        return new Stat_report(V(0), V(1), V(2), V(3), V(4), V(5), V(6), S(StrAllocator, 64), S(StrSimd, 128));
    }

    public string Version()
    {
        byte* buf = stackalloc byte[4096];
        NativeMethods.hat_version(Handle, buf, 4096);
        GC.KeepAlive(this);
        return Marshal.PtrToStringUTF8((IntPtr)buf) ?? "";
    }

    /// <summary>HAT_trie_destroy: frees the trie and returns its max trie depth (0 if already destroyed).</summary>
    public ulong Destroy()
    {
        IntPtr h = _h;
        _h = IntPtr.Zero;
        if (h != IntPtr.Zero) _depth = NativeMethods.hat_free(h); else return 0;
        GC.SuppressFinalize(this);
        return _depth;
    }

    public void Dispose() => Destroy();
}
