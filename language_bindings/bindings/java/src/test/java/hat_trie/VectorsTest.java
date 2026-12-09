//
// Project: HAT-trie NG
// Version: 1.0
// File:    VectorsTest.java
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
import java.lang.foreign.MemorySegment;
import java.lang.foreign.ValueLayout;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HexFormat;
import java.util.Optional;

/** Runs tests/vectors.tsv (path = first argument) plus payload / stats / error checks. */
public final class VectorsTest {
    static void check(boolean ok, String what) { if (!ok) { System.err.println("FAIL " + what); System.exit(1); } }

    /** Streams the records of one kind: fn(index, key, payload1, payload2). */
    interface Rec { void run(int i, byte[] key, long p1, long p2); }

    static void records(Path path, String kind, Rec fn) throws Exception {
        try (var lines = Files.lines(path)) {
            int[] i = {0};
            for (var it = lines.iterator(); it.hasNext(); ) {
                String[] f = it.next().split("\t", -1);
                if (f[0].equals(kind)) fn.run(i[0]++, HexFormat.of().parseHex(f[1]), Long.parseLong(f[2]), Long.parseLong(f[3]));
            }
        }
    }

    static int workload(Path path, int slots, int limit) throws Exception {
        HAT_trie ds = new HAT_trie(slots, limit);
        int[] n = {0};
        records(path, "P", (i, k, p1, p2) -> { check(ds.insert(k, Payload.of(p1)), "insert"); n[0]++; });
        records(path, "P", (i, k, p1, p2) -> {
            check(ds.search(k).map(Payload::bits).orElse(-1L) == p1, "search");
            check(!ds.insert(k, Payload.of(p1 + 1)) && ds.search(k).get().bits() == p1, "insert overwrote");
        });
        records(path, "P", (i, k, p1, p2) -> { check(ds.update(k, Payload.of(p2)) && ds.search(k).get().bits() == p2, "update"); });
        records(path, "A", (i, k, p1, p2) -> check(ds.search(k).isEmpty() && !ds.update(k, Payload.of(1)) && !ds.remove(k), "absent"));
        records(path, "P", (i, k, p1, p2) -> { if (i % 2 == 0) check(ds.remove(k), "remove even"); });
        records(path, "P", (i, k, p1, p2) -> {
            var v = ds.search(k);
            check(i % 2 == 0 ? v.isEmpty() : v.isPresent() && v.get().bits() == p2, "search after remove");
        });
        records(path, "P", (i, k, p1, p2) -> check(ds.remove(k) == (i % 2 == 1), "second remove"));
        records(path, "P", (i, k, p1, p2) -> check(ds.search(k).isEmpty(), "found after all removed"));
        check(ds.get_stats().hash_slots() == slots, "stats");
        check(ds.destroy() >= 0, "destroy");
        return n[0];
    }

    public static void main(String[] args) throws Exception {
        HAT_trie ds = new HAT_trie(2048, 16384);
        int n = 0;
        for (String line : Files.readAllLines(Path.of(args[0]))) {
            if (line.isEmpty() || line.startsWith("#")) continue;
            String[] f = line.split("\t", -1);
            byte[] key = HexFormat.of().parseHex(f[1]);
            n++;
            String got;
            try {
                switch (f[0]) {
                    case "insert" -> got = ds.insert(key, Payload.of(Long.parseUnsignedLong(f[2]))) ? "1" : "0";
                    case "update" -> got = ds.update(key, Payload.of(Long.parseUnsignedLong(f[2]))) ? "1" : "0";
                    case "remove" -> got = ds.remove(key) ? "1" : "0";
                    default -> {
                        Optional<Payload> v = ds.search(key);
                        got = v.isEmpty() ? "0" : "1:" + v.get().toUnsignedString();
                    }
                }
            } catch (IllegalArgumentException e) { got = "err"; }
            check(got.equals(f[3]), f[0] + " " + f[1].substring(0, Math.min(16, f[1].length())) + ".. got " + got + " expected " + f[3]);
        }

        byte[] big = "abcXdef".getBytes(StandardCharsets.UTF_8);   // a prefix of a larger buffer
        ds.insert(java.util.Arrays.copyOf(big, 3), Payload.of(5)); check(ds.search("abc").get().bits() == 5, "prefix key");
        ds.insert("héllo", Payload.of(42)); check(ds.search("héllo").get().bits() == 42, "utf-8 key");
        Stat_report st = ds.get_stats();
        check(st.hash_slots() == 2048 && !st.allocator().isEmpty() && st.SIMD_details() != null && !ds.version().isEmpty(), "stats/version");

        for (int[] bad : new int[][] {{1, 16384}, {2048, 1}}) {
            try { new HAT_trie(bad[0], bad[1]); check(false, "init " + bad[0] + "/" + bad[1] + " should fail"); }
            catch (IllegalArgumentException expected) { }
        }
        new HAT_trie(2048, 8192).destroy();
        new HAT_trie(1024, 16384).destroy();   // different hash_slots is fine

        // payloads: integer, 8-byte string, pointer to memory you manage
        ds.insert("p-max", Payload.of(-1L)); check(ds.search("p-max").get().toUnsignedString().equals("18446744073709551615"), "max payload");
        ds.insert("p-str", Payload.ofString("12345678"));
        check(new String(ds.search("p-str").get().toBytes(), StandardCharsets.UTF_8).equals("12345678"), "8-byte string");
        ds.insert("p-short", Payload.ofString("abc"));
        check(java.util.Arrays.equals(ds.search("p-short").get().toBytes(), new byte[] {'a', 'b', 'c', 0, 0, 0, 0, 0}), "short string");
        try { Payload.ofString("123456789"); check(false, "long string"); } catch (IllegalArgumentException expected) { }
        try (Arena a = Arena.ofConfined()) {
            MemorySegment block = a.allocateFrom("block of memory");
            ds.insert("p-ptr", Payload.ofPointer(block));
            MemorySegment p = ds.search("p-ptr").get().toPointer().reinterpret(5);
            check(new String(p.toArray(ValueLayout.JAVA_BYTE), StandardCharsets.UTF_8).equals("block"), "pointer payload");
        }
        ds.insert("p-null", Payload.NULL); check(ds.search("p-null").get().bits() == 0, "null payload");

        check(ds.destroy() != 0 && ds.destroy() == 0, "destroy depth");
        try { ds.search("x"); check(false, "use after destroy"); } catch (IllegalStateException expected) { }

        Path random = Path.of(System.getenv().getOrDefault("HAT_TRIE_RANDOM", Path.of(args[0]).resolveSibling("data/random.tsv").toString()));
        if (Files.exists(random)) {
            int nrand = 0;
            for (int[] cfg : new int[][] {{512, 16}, {2048, 16384}}) nrand = workload(random, cfg[0], cfg[1]);
            System.out.println("java: random workload OK (" + nrand + " keys x 2 configs)");
        } else System.out.println("java: random workload skipped (run tests/gen_random.py)");
        System.out.println("java: " + n + " vectors OK");
    }
}
