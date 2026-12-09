//
// Project: HAT-trie NG
// Version: 1.0
// File:    Program.cs
//
// Copyright (C) 2026 Dr. Nikolas Askitis
//
// This file is part of HAT-trie NG.
//
// Licensed under the GNU General Public License
// version 3.0 only (GPL-3.0-only). See LICENSE for details.
// SPDX-License-Identifier: GPL-3.0-only
//

using System.Text;
using HatTrie;

static void Check(bool ok, string what) { if (!ok) { Console.Error.WriteLine("FAIL " + what); Environment.Exit(1); } }

var ds = new HAT_trie(2048, 16384);
int n = 0;
foreach (var line in File.ReadLines(args[0]))
{
    if (line.Length == 0 || line[0] == '#') continue;
    var f = line.Split('\t');
    byte[] key = Convert.FromHexString(f[1]);
    n++;
    string got;
    try
    {
        switch (f[0])
        {
            case "insert": got = ds.Insert(key, ulong.Parse(f[2])) ? "1" : "0"; break;
            case "update": got = ds.Update(key, ulong.Parse(f[2])) ? "1" : "0"; break;
            case "remove": got = ds.Remove(key) ? "1" : "0"; break;
            default: got = ds.Search(key, out Payload v) ? "1:" + v.Bits : "0"; break;
        }
    }
    catch (ArgumentException) { got = "err"; }
    Check(got == f[3], $"{f[0]} {f[1][..Math.Min(16, f[1].Length)]}.. got {got} expected {f[3]}");
}

ds.Insert(Encoding.UTF8.GetBytes("abcXdef").AsSpan(0, 3), 5); Check(ds.Search("abc", out var pa) && pa.Bits == 5, "prefix key");
ds.Insert("héllo", 42); Check(ds.Search("héllo", out var hp) && hp.Bits == 42, "utf-8 key");
var st = ds.Get_stats();
Check(st.hash_slots == 2048 && st.allocator.Length > 0 && st.SIMD_details != null && ds.Version().Length > 0, "stats/version");

foreach (var (s, b) in new[] { (1u, 16384u), (2048u, 1u) })
{
    try { new HAT_trie(s, b); Check(false, $"init {s}/{b} should fail"); } catch (ArgumentException) { }
}
new HAT_trie(2048, 8192).Destroy();
new HAT_trie(1024, 16384).Destroy();   // different hash_slots is fine

// payloads: integer, 8-byte string, pointer to memory you manage
ds.Insert("p-max", ulong.MaxValue); ds.Search("p-max", out var pm); Check(pm.Bits == ulong.MaxValue, "max payload");
ds.Insert("p-str", Payload.FromString("12345678")); ds.Search("p-str", out var ps);
Check(Encoding.UTF8.GetString(ps.ToBytes()) == "12345678", "8-byte string");
ds.Insert("p-short", Payload.FromString("abc")); ds.Search("p-short", out var psh);
Check(psh.ToBytes().SequenceEqual(new byte[] { 97, 98, 99, 0, 0, 0, 0, 0 }), "short string");
try { Payload.FromString("123456789"); Check(false, "long string"); } catch (ArgumentException) { }
unsafe
{
    IntPtr block = System.Runtime.InteropServices.Marshal.StringToHGlobalAnsi("block of memory");
    ds.Insert("p-ptr", Payload.FromPointer(block)); ds.Search("p-ptr", out var pp);
    Check(System.Runtime.InteropServices.Marshal.PtrToStringAnsi(pp.ToPointer(), 5) == "block" && pp.ToPointer() == block, "pointer payload");
    System.Runtime.InteropServices.Marshal.FreeHGlobal(block);
}
ds.Insert("p-null", Payload.Null); ds.Search("p-null", out var pn); Check(pn.Bits == 0, "null payload");

Check(ds.Destroy() != 0 && ds.Destroy() == 0, "destroy depth");
try { ds.Search("x", out _); Check(false, "use after destroy"); } catch (ObjectDisposedException) { }

// ---- random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
string random = Environment.GetEnvironmentVariable("HAT_TRIE_RANDOM") ?? Path.Combine(Path.GetDirectoryName(Path.GetFullPath(args[0]))!, "data", "random.tsv");
static IEnumerable<(int i, byte[] key, ulong p1, ulong p2)> Records(string path, string kind)
{
    int i = 0;
    foreach (var line in File.ReadLines(path))
    {
        var f = line.Split('\t');
        if (f[0] == kind) yield return (i++, Convert.FromHexString(f[1]), ulong.Parse(f[2]), ulong.Parse(f[3]));
    }
}
static int Workload(string path, uint slots, uint limit)
{
    var ds = new HAT_trie(slots, limit);
    int np = 0;
    foreach (var (_, k, p1, _) in Records(path, "P")) { Check(ds.Insert(k, p1), "insert"); np++; }
    foreach (var (_, k, p1, _) in Records(path, "P"))
    {
        Check(ds.Search(k, out var v) && v.Bits == p1, "search");
        Check(!ds.Insert(k, p1 + 1) && ds.Search(k, out v) && v.Bits == p1, "insert overwrote");
    }
    foreach (var (_, k, _, p2) in Records(path, "P")) Check(ds.Update(k, p2) && ds.Search(k, out var v) && v.Bits == p2, "update");
    foreach (var (_, k, _, _) in Records(path, "A")) Check(!ds.Search(k, out _) && !ds.Update(k, 1) && !ds.Remove(k), "absent");
    foreach (var (i, k, _, _) in Records(path, "P")) if (i % 2 == 0) Check(ds.Remove(k), "remove even");
    foreach (var (i, k, _, p2) in Records(path, "P"))
    {
        bool found = ds.Search(k, out var v);
        Check(i % 2 == 0 ? !found : found && v.Bits == p2, "search after remove");
    }
    foreach (var (i, k, _, _) in Records(path, "P")) Check(ds.Remove(k) == (i % 2 == 1), "second remove");
    foreach (var (_, k, _, _) in Records(path, "P")) Check(!ds.Search(k, out _), "found after all removed");
    Check(ds.Get_stats().hash_slots == slots, "stats");
    Check(ds.Destroy() >= 0, "destroy");
    return np;
}
if (File.Exists(random))
{
    int nrand = 0;
    foreach (var (s, l) in new[] { (512u, 16u), (2048u, 16384u) }) nrand = Workload(random, s, l);
    Console.WriteLine($"csharp: random workload OK ({nrand} keys x 2 configs)");
}
else Console.WriteLine("csharp: random workload skipped (run tests/gen_random.py)");
Console.WriteLine($"csharp: {n} vectors OK");
