#
# Project: HAT-trie NG
# Version: 1.0
# File:    concurrency_test.exs
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

defmodule HAT_trieConcurrencyTest do
  use ExUnit.Case, async: false

  # Several processes share one handle. In the thread-safe build their calls run concurrently; in the
  # single-threaded build the NIF serialises them. Either way every call must return the right answer.
  @writers 4
  @keys 5_000

  defp key(w, k), do: "w#{w}_key_#{k}"

  test "processes sharing one handle: disjoint inserts, concurrent searches, updates and removes" do
    ds = HAT_trie.init!(2048, 16384)

    readers =
      for r <- 1..4 do
        Task.async(fn ->
          for i <- 1..20_000 do
            w = rem(i * 7 + r, @writers)
            k = rem(i * 13 + r, @keys)
            # a key is either not there yet / removed (nil), or holds one of its two values
            case HAT_trie.search(ds, key(w, k)) do
              nil -> :ok
              v when v == w * @keys + k + 1 or v == w * @keys + k + 1_000_000 -> :ok
              other -> flunk("bad payload #{inspect(other)} for #{key(w, k)}")
            end
          end
        end)
      end

    writers =
      for w <- 0..(@writers - 1) do
        Task.async(fn ->
          for k <- 0..(@keys - 1), do: assert(HAT_trie.insert(ds, key(w, k), w * @keys + k + 1))
          for k <- 1..(@keys - 1)//2, do: assert(HAT_trie.update(ds, key(w, k), w * @keys + k + 1_000_000))
          for k <- 0..(@keys - 1)//4, do: assert(HAT_trie.remove(ds, key(w, k)))
        end)
      end

    Task.await_many(writers, 60_000)
    Task.await_many(readers, 60_000)

    for w <- 0..(@writers - 1), k <- 0..(@keys - 1) do
      want =
        cond do
          rem(k, 4) == 0 -> nil
          rem(k, 2) == 1 -> w * @keys + k + 1_000_000
          true -> w * @keys + k + 1
        end

      assert HAT_trie.search(ds, key(w, k)) == want
    end

    assert is_integer(HAT_trie.destroy(ds))
  end

  test "destroy while other processes are using the handle never crashes" do
    ds = HAT_trie.init!(2048, 16384)
    for k <- 0..999, do: HAT_trie.insert(ds, "k#{k}", k + 1)

    users =
      for _ <- 1..4 do
        Task.async(fn ->
          for i <- 1..50_000 do
            try do
              case HAT_trie.search(ds, "k#{rem(i, 1000)}") do
                nil -> :ok
                v when is_integer(v) -> :ok
              end
            rescue
              # once destroyed, the wrapper raises (the NIF answers {:error, :destroyed})
              ArgumentError -> :destroyed
            end
          end
        end)
      end

    Process.sleep(5)
    assert is_integer(HAT_trie.destroy(ds))
    Task.await_many(users, 60_000)
  end
end
