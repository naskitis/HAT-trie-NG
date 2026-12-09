//
// Project: HAT-trie NG
// Version: 1.0
// File:    HAT_trie.java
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

import java.lang.foreign.Arena;
import java.lang.foreign.FunctionDescriptor;
import java.lang.foreign.Linker;
import java.lang.foreign.MemorySegment;
import java.lang.foreign.SymbolLookup;
import java.lang.foreign.ValueLayout;
import java.lang.invoke.MethodHandle;
import java.lang.ref.Cleaner;
import java.lang.ref.Reference;
import java.nio.charset.StandardCharsets;
import java.util.Optional;

import static java.lang.foreign.ValueLayout.ADDRESS;
import static java.lang.foreign.ValueLayout.JAVA_BYTE;
import static java.lang.foreign.ValueLayout.JAVA_INT;
import static java.lang.foreign.ValueLayout.JAVA_LONG;

/**
 * HAT-trie NG dictionary: byte-string keys (up to {@link #MAX_KEY_LEN} bytes, empty allowed) to
 * 8-byte {@link Payload} words. Requires Java 22+ (java.lang.foreign); run with
 * {@code --enable-native-access=ALL-UNNAMED}. Thread-safe: searches run in parallel, insert/update/remove are exclusive; do not call close() while other threads are still using the instance.
 *
 * <pre>{@code
 * try (HAT_trie ds = new HAT_trie(2048, 16384)) {
 *     ds.insert("foo", Payload.of(1));
 *     ds.search("foo");                      // Optional[Payload[bits=1]]
 * }
 * }</pre>
 */
public final class HAT_trie implements AutoCloseable {
    public static final int MAX_KEY_LEN = 32767;
    private static final int ABI = 1;
    private static final String[] U64 = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
        "num_tries", "max_trie_depth"};
    private static final int STR_ALLOCATOR = U64.length * 8, STR_SIMD = STR_ALLOCATOR + 64, STATS_SIZE = STR_SIMD + 128;

    private static final Linker LINKER = Linker.nativeLinker();
    private static final SymbolLookup LIB = Native.load();
    private static final Cleaner CLEANER = Cleaner.create();

    private static MethodHandle fn(String name, FunctionDescriptor fd, Linker.Option... options) {
        return LINKER.downcallHandle(LIB.find(name).orElseThrow(() -> new UnsatisfiedLinkError(name)), fd, options);
    }

    // The four dictionary operations are short calls that take the key as (pointer, length). Declaring them critical
    // lets the key's own byte[] be passed to native code directly (no copy into native memory) and skips the
    // thread-state transition; the call must not call back into Java, which these never do. It can wait briefly on the
    // trie's internal lock while another thread is inserting/updating/removing; a garbage collection requested meanwhile
    // waits for that call to return (a short stall under heavy write contention, never a deadlock).
    private static final Linker.Option CRITICAL = Linker.Option.critical(true);

    private static final MethodHandle ABI_VERSION = fn("hat_abi_version", FunctionDescriptor.of(JAVA_INT));
    private static final MethodHandle NEW = fn("hat_new", FunctionDescriptor.of(ADDRESS, JAVA_INT, JAVA_INT));
    private static final MethodHandle FREE = fn("hat_free", FunctionDescriptor.of(JAVA_LONG, ADDRESS));
    private static final MethodHandle INSERT = fn("hat_insert", FunctionDescriptor.of(JAVA_INT, ADDRESS, ADDRESS, JAVA_LONG, JAVA_LONG), CRITICAL);
    private static final MethodHandle UPDATE = fn("hat_update", FunctionDescriptor.of(JAVA_INT, ADDRESS, ADDRESS, JAVA_LONG, JAVA_LONG), CRITICAL);
    private static final MethodHandle REMOVE = fn("hat_remove", FunctionDescriptor.of(JAVA_INT, ADDRESS, ADDRESS, JAVA_LONG), CRITICAL);
    private static final MethodHandle SEARCH = fn("hat_search", FunctionDescriptor.of(JAVA_INT, ADDRESS, ADDRESS, JAVA_LONG, ADDRESS), CRITICAL);
    private static final MethodHandle GET_STATS = fn("hat_get_stats", FunctionDescriptor.of(JAVA_INT, ADDRESS, ADDRESS));
    private static final MethodHandle VERSION = fn("hat_version", FunctionDescriptor.of(JAVA_LONG, ADDRESS, ADDRESS, JAVA_LONG));

    static {
        try {
            int abi = (int) ABI_VERSION.invokeExact();
            if (abi != ABI) throw new UnsatisfiedLinkError("hat_trie: ABI " + abi + " != expected " + ABI);
        } catch (Throwable t) {
            throw rethrow(t);
        }
    }

    /** One 8-byte result slot per thread: searches run in parallel, so they must not share an out-parameter. */
    private static final ThreadLocal<MemorySegment> OUT = ThreadLocal.withInitial(() -> Arena.ofAuto().allocate(8, 8));

    /** Native state; also what the Cleaner frees if the trie is dropped without destroy(). */
    private static final class State implements Runnable {
        MemorySegment handle;
        long depth;

        @Override public void run() {
            if (handle == null) return;
            try {
                depth = (long) FREE.invokeExact(handle);
            } catch (Throwable t) {
                throw rethrow(t);
            } finally {
                handle = null;
            }
        }
    }

    private final State st = new State();
    private final Cleaner.Cleanable cleanable;

    /** HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit). */
    public HAT_trie(int hash_slots, int bucket_size_lim) {
        try {
            MemorySegment h = (MemorySegment) NEW.invokeExact(hash_slots, bucket_size_lim);
            if (h.equals(MemorySegment.NULL)) {
                throw new IllegalArgumentException("HAT_trie_init failed: hash_slots / bucket_size_lim out of range");
            }
            st.handle = h;
        } catch (Throwable t) {
            throw rethrow(t);
        }
        cleanable = CLEANER.register(this, st);
    }

    public HAT_trie() { this(0, 0); }

    private MemorySegment handle() {
        if (st.handle == null) throw new IllegalStateException("HAT_trie is destroyed");
        return st.handle;
    }

    private static byte[] bytes(String key) { return key.getBytes(StandardCharsets.UTF_8); }

    private static MemorySegment key(byte[] key) { return MemorySegment.ofArray(key); }   // heap segment: passed in place

    private static int check(int rc) {
        if (rc >= 0) return rc;
        if (rc == -1) throw new OutOfMemoryError("HAT_trie: out of memory");
        if (rc == -3) throw new IllegalArgumentException("HAT_trie: key longer than " + MAX_KEY_LEN + " bytes");
        throw new IllegalArgumentException("HAT_trie: invalid argument");
    }

    /** HAT_trie_insert: true if the key was new; false if it already existed (payload unchanged). */
    public boolean insert(byte[] key, Payload payload) {
        try { return check((int) INSERT.invokeExact(handle(), key(key), (long) key.length, payload.bits())) == 1; }
        catch (Throwable t) { throw rethrow(t); }
        finally { Reference.reachabilityFence(this); }
    }
    public boolean insert(String key, Payload payload) { return insert(bytes(key), payload); }

    /** HAT_trie_update: true if the key existed and was updated. */
    public boolean update(byte[] key, Payload payload) {
        try { return check((int) UPDATE.invokeExact(handle(), key(key), (long) key.length, payload.bits())) == 1; }
        catch (Throwable t) { throw rethrow(t); }
        finally { Reference.reachabilityFence(this); }
    }
    public boolean update(String key, Payload payload) { return update(bytes(key), payload); }

    /** HAT_trie_remove: true if the key existed and was removed. */
    public boolean remove(byte[] key) {
        try { return check((int) REMOVE.invokeExact(handle(), key(key), (long) key.length)) == 1; }
        catch (Throwable t) { throw rethrow(t); }
        finally { Reference.reachabilityFence(this); }
    }
    public boolean remove(String key) { return remove(bytes(key)); }

    /** HAT_trie_search: the stored payload word, or empty if the key is absent. */
    public Optional<Payload> search(byte[] key) {
        try {
            MemorySegment out = OUT.get();
            int rc = check((int) SEARCH.invokeExact(handle(), key(key), (long) key.length, out));
            return rc == 1 ? Optional.of(new Payload(out.get(JAVA_LONG, 0))) : Optional.empty();
        } catch (Throwable t) { throw rethrow(t); }
        finally { Reference.reachabilityFence(this); }
    }
    public Optional<Payload> search(String key) { return search(bytes(key)); }

    /** HAT_trie_get_stats (max_trie_depth is also returned by destroy()). */
    public Stat_report get_stats() {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment s = a.allocate(STATS_SIZE, 8);
            check((int) GET_STATS.invokeExact(handle(), s));
            long[] v = new long[U64.length];
            for (int i = 0; i < v.length; i++) v[i] = s.get(JAVA_LONG, i * 8L);
            return new Stat_report(v[0], v[1], v[2], v[3], v[4], v[5], v[6], s.getString(STR_ALLOCATOR), s.getString(STR_SIMD));
        } catch (Throwable t) { throw rethrow(t); }
        finally { Reference.reachabilityFence(this); }
    }

    public String version() {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment buf = a.allocate(4096, 1);
            long n = (long) VERSION.invokeExact(handle(), buf, 4096L);
            return buf.getString(0);
        } catch (Throwable t) { throw rethrow(t); }
        finally { Reference.reachabilityFence(this); }
    }

    /** HAT_trie_destroy: frees the trie and returns its max trie depth (0 if already destroyed). */
    public long destroy() {
        if (st.handle == null) return 0;
        cleanable.clean();
        return st.depth;
    }

    @Override public void close() { destroy(); }

    @SuppressWarnings("unchecked")
    private static <T extends Throwable> RuntimeException rethrow(Throwable t) throws T {
        throw (T) t;
    }
}
