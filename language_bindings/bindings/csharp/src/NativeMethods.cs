//
// Project: HAT-trie NG
// Version: 1.0
// File:    NativeMethods.cs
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
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;

namespace HatTrie;

internal static unsafe class NativeMethods
{
    private const string Lib = "hat_trie";

    static NativeMethods()
    {
        NativeLibrary.SetDllImportResolver(typeof(NativeMethods).Assembly, Resolve);
        if (hat_abi_version() != 1) throw new DllNotFoundException("hat_trie: native ABI mismatch");
    }

    // HAT_TRIE_LIB override, else runtimes/<rid>/native/ next to the assembly (the NuGet layout), else next to it.
    private static IntPtr Resolve(string name, Assembly asm, DllImportSearchPath? path)
    {
        if (name != Lib) return IntPtr.Zero;
        string? over = Environment.GetEnvironmentVariable("HAT_TRIE_LIB");
        if (over != null) return NativeLibrary.Load(over);

        string os = OperatingSystem.IsWindows() ? "win" : OperatingSystem.IsMacOS() ? "osx" : "linux";
        string arch = RuntimeInformation.OSArchitecture == Architecture.Arm64 ? "arm64" : "x64";
        string file = OperatingSystem.IsWindows() ? "hat_trie.dll" : OperatingSystem.IsMacOS() ? "libhat_trie.dylib" : "libhat_trie.so";
        string dir = Path.GetDirectoryName(asm.Location) ?? AppContext.BaseDirectory;
        foreach (string candidate in new[] { Path.Combine(dir, "runtimes", $"{os}-{arch}", "native", file), Path.Combine(dir, file) })
            if (File.Exists(candidate)) return NativeLibrary.Load(candidate);
        return IntPtr.Zero;   // fall back to the default probing
    }

    [DllImport(Lib)] internal static extern uint hat_abi_version();
    [DllImport(Lib)] internal static extern IntPtr hat_new(uint hash_slots, uint bucket_size_lim);
    [DllImport(Lib)] internal static extern ulong hat_free(IntPtr t);
    [DllImport(Lib)] internal static extern int hat_insert(IntPtr t, byte* key, nuint len, ulong value);
    [DllImport(Lib)] internal static extern int hat_update(IntPtr t, byte* key, nuint len, ulong value);
    [DllImport(Lib)] internal static extern int hat_remove(IntPtr t, byte* key, nuint len);
    [DllImport(Lib)] internal static extern int hat_search(IntPtr t, byte* key, nuint len, ulong* outValue);
    [DllImport(Lib)] internal static extern int hat_get_stats(IntPtr t, byte* outStats);
    [DllImport(Lib)] internal static extern nuint hat_version(IntPtr t, byte* buf, nuint cap);
}
