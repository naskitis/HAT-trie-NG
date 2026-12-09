#
# Project: HAT-trie NG
# Version: 1.0
# File:    vectors_test.exs
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

defmodule HAT_trieTest do
  use ExUnit.Case, async: false

  @vectors Path.expand("../../../tests/vectors.tsv", __DIR__)

  defp run_vector(ds, [op, kh, arg, expect]) do
    key = Base.decode16!(kh, case: :lower)

    got =
      try do
        case op do
          "insert" -> if HAT_trie.insert(ds, key, String.to_integer(arg)), do: "1", else: "0"
          "update" -> if HAT_trie.update(ds, key, String.to_integer(arg)), do: "1", else: "0"
          "remove" -> if HAT_trie.remove(ds, key), do: "1", else: "0"
          "search" -> (case HAT_trie.search(ds, key), do: (nil -> "0"; v -> "1:#{v}"))
        end
      rescue
        ArgumentError -> "err"
      end

    assert got == expect, "#{op} #{String.slice(kh, 0, 16)}.."
  end

  test "shared vectors" do
    ds = HAT_trie.init!(2048, 16384)

    n =
      @vectors
      |> File.stream!()
      |> Stream.map(&String.trim_trailing(&1, "\n"))
      |> Stream.reject(&(&1 == "" or String.starts_with?(&1, "#")))
      |> Enum.map(&run_vector(ds, String.split(&1, "\t")))
      |> length()

    # a prefix of a larger binary (the NIF must terminate the key itself)
    <<prefix::binary-size(3), _::binary>> = "abcXdef"
    assert HAT_trie.insert(ds, prefix, 5)
    assert HAT_trie.search(ds, "abc") == 5

    stats = HAT_trie.get_stats(ds)
    assert stats.hash_slots == 2048 and stats.allocator != "" and is_binary(stats[:SIMD_details])
    assert HAT_trie.version(ds) != ""

    assert {:error, :init_failed} = HAT_trie.init(1, 16384)
    assert {:error, :init_failed} = HAT_trie.init(2048, 1)
    for slots <- [2048, 1024], do: HAT_trie.destroy(HAT_trie.init!(slots, 8192))

    # payloads: integer, 8-byte string, address-as-integer
    max = Bitwise.bsl(1, 64) - 1
    HAT_trie.insert(ds, "p-max", max)
    assert HAT_trie.search(ds, "p-max") == max
    HAT_trie.insert(ds, "p-str", "12345678")
    assert HAT_trie.payload_to_bytes(HAT_trie.search(ds, "p-str")) == "12345678"
    HAT_trie.insert(ds, "p-short", "abc")
    assert HAT_trie.payload_to_bytes(HAT_trie.search(ds, "p-short")) == "abc" <> <<0, 0, 0, 0, 0>>
    assert_raise ArgumentError, fn -> HAT_trie.insert(ds, "p-long", "123456789") end
    assert_raise ArgumentError, fn -> HAT_trie.insert(ds, "p-neg", -1) end

    # one handle shared by many processes (the NIF serialises calls)
    1..8
    |> Enum.map(fn t -> Task.async(fn -> for i <- 1..500, do: HAT_trie.insert(ds, "c-#{t}-#{i}", i) end) end)
    |> Task.await_many()

    for t <- 1..8, i <- 1..500, do: assert(HAT_trie.search(ds, "c-#{t}-#{i}") == i)

    assert HAT_trie.destroy(ds) > 0
    assert_raise ArgumentError, fn -> HAT_trie.search(ds, "x") end
    IO.puts("elixir: #{n} vectors OK")
  end

  # random workload: stream tests/data/random.tsv, insert / search / update / remove 10,000 keys
  @random System.get_env("HAT_TRIE_RANDOM") || Path.expand("../../../tests/data/random.tsv", __DIR__)

  defp records(kind) do
    @random
    |> File.stream!()
    |> Stream.map(&String.split(String.trim_trailing(&1, "\n"), "\t"))
    |> Stream.filter(fn [k | _] -> k == kind end)
    |> Stream.map(fn [_, kh, p1, p2] -> {Base.decode16!(kh, case: :lower), String.to_integer(p1), String.to_integer(p2)} end)
    |> Stream.with_index()
  end

  defp workload(slots, limit) do
    ds = HAT_trie.init!(slots, limit)
    n = Enum.reduce(records("P"), 0, fn {{k, p1, _}, _}, n -> assert HAT_trie.insert(ds, k, p1) === true; n + 1 end)

    for {{k, p1, _}, _} <- records("P") do
      assert HAT_trie.search(ds, k) == p1
      assert HAT_trie.insert(ds, k, p1 + 1) === false and HAT_trie.search(ds, k) == p1
    end

    for {{k, _, p2}, _} <- records("P"), do: (assert HAT_trie.update(ds, k, p2) === true and HAT_trie.search(ds, k) == p2)

    for {{k, _, _}, _} <- records("A") do
      assert HAT_trie.search(ds, k) == nil and HAT_trie.update(ds, k, 1) === false and HAT_trie.remove(ds, k) === false
    end

    for {{k, _, _}, i} <- records("P"), rem(i, 2) == 0, do: assert(HAT_trie.remove(ds, k) === true)
    for {{k, _, p2}, i} <- records("P"), do: assert(HAT_trie.search(ds, k) == if(rem(i, 2) == 0, do: nil, else: p2))
    for {{k, _, _}, i} <- records("P"), do: assert(HAT_trie.remove(ds, k) === (rem(i, 2) == 1))
    for {{k, _, _}, _} <- records("P"), do: assert(HAT_trie.search(ds, k) == nil)
    assert HAT_trie.get_stats(ds).hash_slots == slots
    HAT_trie.destroy(ds)
    n
  end

  test "random workload" do
    if File.exists?(@random) do
      n = for {slots, limit} <- [{512, 16}, {2048, 16384}], do: workload(slots, limit)
      IO.puts("elixir: random workload OK (#{hd(n)} keys x 2 configs)")
    else
      IO.puts("elixir: random workload skipped (run tests/gen_random.py)")
    end
  end
end
