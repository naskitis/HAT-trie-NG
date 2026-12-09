//
// Project: HAT-trie NG
// Version: 1.0
// File:    Native.java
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

import java.io.IOException;
import java.io.InputStream;
import java.lang.foreign.Arena;
import java.lang.foreign.SymbolLookup;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Locale;

/** Locates libhat_trie: HAT_TRIE_LIB / -Dhat_trie.lib override, else the copy bundled in the jar. */
final class Native {
    private Native() {}

    static SymbolLookup load() {
        String override = System.getProperty("hat_trie.lib", System.getenv("HAT_TRIE_LIB"));
        Path path = override != null ? Path.of(override) : extractBundled();
        return SymbolLookup.libraryLookup(path, Arena.global());
    }

    private static Path extractBundled() {
        String os = System.getProperty("os.name").toLowerCase(Locale.ROOT);
        String osDir = os.contains("mac") || os.contains("darwin") ? "macos" : os.contains("win") ? "windows" : "linux";
        String ext = osDir.equals("macos") ? "dylib" : osDir.equals("windows") ? "dll" : "so";
        String arch = System.getProperty("os.arch").toLowerCase(Locale.ROOT);
        String archDir = arch.equals("amd64") || arch.equals("x86_64") ? "x86_64" : arch.equals("arm64") ? "aarch64" : arch;
        String name = "libhat_trie." + ext;
        String resource = "/native/" + osDir + "-" + archDir + "/" + name;
        try (InputStream in = Native.class.getResourceAsStream(resource)) {
            if (in == null) throw new UnsatisfiedLinkError("hat_trie: " + resource + " not found in the jar (run `make bindings`)");
            Path dir = Files.createTempDirectory("hat_trie");
            Path file = dir.resolve(name);
            Files.copy(in, file, StandardCopyOption.REPLACE_EXISTING);
            file.toFile().deleteOnExit();
            dir.toFile().deleteOnExit();
            return file;
        } catch (IOException e) {
            throw new UnsatisfiedLinkError("hat_trie: cannot extract native library: " + e);
        }
    }
}
