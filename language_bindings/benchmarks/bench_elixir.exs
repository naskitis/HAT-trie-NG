#
# Project: HAT-trie NG
# Version: 1.0
# File:    bench_elixir.exs
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Run:  cd bindings/elixir && MIX_ENV=test mix run ../../benchmarks/bench_elixir.exs
path = Path.expand("../../tests/data/random.tsv", __DIR__ |> then(fn _ -> File.cwd!() end))
keys =
  File.stream!(path)
  |> Stream.filter(&String.starts_with?(&1, "P"))
  |> Stream.take(10_000)
  |> Enum.map(fn l -> l |> String.split("\t") |> Enum.at(1) |> Base.decode16!(case: :lower) end)

# Best of 5 rounds, each on a fresh trie: insert (timed), one untimed search pass (warm-up), then 100 timed passes.
rounds =
  for _ <- 1..5 do
    ds = HAT_trie.init!(2048, 16384)
    {ins, _} = :timer.tc(fn -> keys |> Enum.with_index(1) |> Enum.each(fn {k, i} -> HAT_trie.insert(ds, k, i) end) end)
    Enum.each(keys, fn k -> HAT_trie.search(ds, k) end)
    {sea, _} = :timer.tc(fn -> Enum.each(1..100, fn _ -> Enum.each(keys, fn k -> HAT_trie.search(ds, k) end) end) end)
    HAT_trie.destroy(ds)
    {ins, sea}
  end

ins = rounds |> Enum.map(&elem(&1, 0)) |> Enum.min()
sea = rounds |> Enum.map(&elem(&1, 1)) |> Enum.min()
IO.puts("elixir   insert #{String.pad_leading(Integer.to_string(round(ins * 1000 / length(keys))), 7)} ns/op   search #{String.pad_leading(Integer.to_string(round(sea * 1000 / (100 * length(keys)))), 7)} ns/op   (NIF)")
