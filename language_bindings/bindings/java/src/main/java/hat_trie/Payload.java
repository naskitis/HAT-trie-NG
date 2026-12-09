//
// Project: HAT-trie NG
// Version: 1.0
// File:    Payload.java
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

package hat_trie;

import java.lang.foreign.MemorySegment;
import java.lang.foreign.ValueLayout;
import java.nio.charset.StandardCharsets;
import java.nio.ByteOrder;

/**
 * The 8-byte word stored after each key. The library never interprets it, so it can be an integer, an
 * 8-byte string, or a pointer to memory you manage. {@code bits} is the raw 64-bit word (unsigned
 * values above Long.MAX_VALUE appear negative; use {@link #toUnsignedString()}).
 */
public record Payload(long bits) {
    public static final Payload NULL = new Payload(0L);

    public static Payload of(long bits) { return new Payload(bits); }

    /** A string of at most 8 UTF-8 bytes, zero-padded (bytes laid out as in memory, native byte order). */
    public static Payload ofString(String s) { return ofBytes(s.getBytes(StandardCharsets.UTF_8)); }

    public static Payload ofBytes(byte[] b) {
        if (b.length > 8) throw new IllegalArgumentException("an 8-byte string payload may be at most 8 bytes");
        byte[] padded = new byte[8];
        System.arraycopy(b, 0, padded, 0, b.length);
        return new Payload(MemorySegment.ofArray(padded).get(ValueLayout.JAVA_LONG_UNALIGNED, 0));
    }

    /** The address of a segment you manage; you keep the memory alive for as long as the trie may hand it back. */
    public static Payload ofPointer(MemorySegment segment) { return new Payload(segment.address()); }

    /** The 8 bytes exactly as stored in memory (native byte order). */
    public byte[] toBytes() {
        byte[] b = new byte[8];
        MemorySegment.ofArray(b).set(ValueLayout.JAVA_LONG_UNALIGNED, 0, bits);
        return b;
    }

    /** A zero-length segment at the address; call {@code .reinterpret(size)} to dereference it. */
    public MemorySegment toPointer() { return MemorySegment.ofAddress(bits); }

    public String toUnsignedString() { return Long.toUnsignedString(bits); }
}
