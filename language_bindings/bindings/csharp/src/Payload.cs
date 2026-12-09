//
// Project: HAT-trie NG
// Version: 1.0
// File:    Payload.cs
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
using System.Buffers.Binary;
using System.Text;

namespace HatTrie;

/// <summary>
/// The 8-byte word stored after each key. The library never interprets it, so it can be an integer, an
/// 8-byte string, or a pointer to memory you manage (you keep that memory alive).
/// </summary>
public readonly record struct Payload(ulong Bits)
{
    public static readonly Payload Null = new(0);

    public static implicit operator Payload(ulong bits) => new(bits);

    public static Payload FromPointer(IntPtr p) => new((ulong)(nuint)p);

    /// <summary>At most 8 bytes, zero-padded, laid out as in memory (native byte order).</summary>
    public static Payload FromBytes(ReadOnlySpan<byte> b)
    {
        if (b.Length > 8) throw new ArgumentException("an 8-byte string payload may be at most 8 bytes");
        Span<byte> padded = stackalloc byte[8];
        b.CopyTo(padded);
        return new(BitConverter.ToUInt64(padded));
    }

    public static Payload FromString(string s) => FromBytes(Encoding.UTF8.GetBytes(s));

    public byte[] ToBytes()
    {
        var b = new byte[8];
        BitConverter.TryWriteBytes(b, Bits);
        return b;
    }

    /// <summary>The payload as a pointer; the memory is yours to manage and keep alive.</summary>
    public IntPtr ToPointer() => (IntPtr)(nuint)Bits;
}
