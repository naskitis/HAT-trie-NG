//
// Project: HAT-trie NG
// Version: 1.0
// File:    Bench.java
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

import hat_trie.*;
import java.nio.file.*;
import java.util.*;

public class Bench {
    public static void main(String[] a) throws Exception {
        List<byte[]> keys = new ArrayList<>();
        try (var lines = Files.lines(Path.of(a.length > 0 ? a[0] : "../tests/data/random.tsv"))) {
            for (var it = lines.iterator(); it.hasNext() && keys.size() < 10000; ) {
                String l = it.next();
                if (l.charAt(0) == 'P') keys.add(HexFormat.of().parseHex(l.split("\t", -1)[1]));
            }
        }
        // Best of ROUNDS rounds, each on a fresh trie: insert (timed), untimed search passes (JIT warm-up), then PASSES timed passes.
        final int ROUNDS = 5, PASSES = 100;
        double ins = Double.MAX_VALUE, sea = Double.MAX_VALUE;
        long sink = 0;
        for (int round = 0; round < ROUNDS; round++) {
            HAT_trie ds = new HAT_trie(2048, 16384);
            long t0 = System.nanoTime();
            for (int i = 0; i < keys.size(); i++) ds.insert(keys.get(i), Payload.of(i + 1));
            ins = Math.min(ins, (System.nanoTime() - t0) / (double) keys.size());
            for (int w = 0; w < 30; w++) for (byte[] k : keys) sink += ds.search(k).get().bits();   // JIT warm-up
            t0 = System.nanoTime();
            for (int r = 0; r < PASSES; r++) for (byte[] k : keys) sink += ds.search(k).get().bits();
            sea = Math.min(sea, (System.nanoTime() - t0) / ((double) PASSES * keys.size()));
            ds.destroy();
        }
        System.out.printf("java     insert %7.0f ns/op   search %7.0f ns/op   (Panama FFM) %d%n", ins, sea, sink & 1);
    }
}
