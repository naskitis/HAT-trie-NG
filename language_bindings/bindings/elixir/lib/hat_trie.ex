#
# Project: HAT-trie NG
# Version: 1.0
# File:    hat_trie.ex
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

defmodule HAT_trie do
  @moduledoc """
  HAT-trie NG dictionary: binary keys (up to 32767 bytes, empty allowed) to 8-byte payload words.

      {:ok, ds} = HAT_trie.init(2048, 16384)
      HAT_trie.insert(ds, "foo", 1)       #=> true  (false if the key already existed)
      HAT_trie.search(ds, "foo")          #=> 1     (nil if absent)
      HAT_trie.destroy(ds)                #=> max trie depth

  A payload is an opaque 64-bit word: an integer `0..2^64-1` (an address is just an integer), or a binary of at
  most 8 bytes (an 8-byte string, zero-padded, native byte order). `search/2` always returns the integer;
  convert with `payload_to_bytes/1`. A trie handle is safe to share between processes (calls are serialised).
  """
  @on_load :load_nif

  @max_key_len 32767
  def max_key_len, do: @max_key_len

  @doc false
  def load_nif do
    path = :filename.join(:code.priv_dir(:hat_trie), ~c"hat_trie_nif")
    :erlang.load_nif(path, 0)
  end

  @type t :: reference()
  @type payload :: non_neg_integer() | binary()

  @doc "HAT_trie_init. 0 selects the library default (512 slots / 8192 bucket limit)."
  @spec init(non_neg_integer(), non_neg_integer()) :: {:ok, t()} | {:error, :init_failed}
  def init(hash_slots \\ 0, bucket_size_lim \\ 0), do: nif_new(hash_slots, bucket_size_lim)

  @doc "Like `init/2` but returns the trie or raises `ArgumentError`."
  @spec init!(non_neg_integer(), non_neg_integer()) :: t()
  def init!(hash_slots \\ 0, bucket_size_lim \\ 0) do
    case init(hash_slots, bucket_size_lim) do
      {:ok, ds} -> ds
      {:error, _} -> raise ArgumentError, "HAT_trie_init failed: hash_slots / bucket_size_lim out of range"
    end
  end

  @doc "HAT_trie_insert: `true` if the key was new, `false` if it already existed (payload unchanged)."
  @spec insert(t(), binary(), payload()) :: boolean()
  def insert(ds, key, payload \\ 0), do: ds |> nif_insert(key, payload) |> ok!()

  @doc "HAT_trie_update: `true` if the key existed and was updated."
  @spec update(t(), binary(), payload()) :: boolean()
  def update(ds, key, payload), do: ds |> nif_update(key, payload) |> ok!()

  @doc "HAT_trie_remove: `true` if the key existed and was removed."
  @spec remove(t(), binary()) :: boolean()
  def remove(ds, key), do: ds |> nif_remove(key) |> ok!()

  @doc "HAT_trie_search: the stored payload word as an integer, or `nil` if absent."
  @spec search(t(), binary()) :: non_neg_integer() | nil
  def search(ds, key), do: ds |> nif_search(key) |> ok!()

  @doc "HAT_trie_get_stats: a map of the stat_report fields (`max_trie_depth` is also returned by `destroy/1`). Read `SIMD_details` as `stats[:SIMD_details]`."
  @spec get_stats(t()) :: map()
  def get_stats(ds), do: ds |> nif_get_stats() |> ok!()

  @doc "HAT_trie_version: the library's version string."
  @spec version(t()) :: binary()
  def version(ds), do: ds |> nif_get_version() |> ok!()

  @doc "HAT_trie_destroy: frees the trie and returns its max trie depth. Using the handle afterwards raises."
  @spec destroy(t()) :: non_neg_integer()
  def destroy(ds), do: ds |> nif_destroy() |> ok!()

  @doc "The 8 bytes of a payload as stored in memory (native byte order); trim trailing zeros for a short string."
  @spec payload_to_bytes(non_neg_integer()) :: <<_::64>>
  def payload_to_bytes(payload), do: <<payload::unsigned-native-64>>

  defp ok!({:error, :key_too_long}), do: raise(ArgumentError, "HAT_trie: key longer than #{@max_key_len} bytes")
  defp ok!({:error, :destroyed}), do: raise(ArgumentError, "HAT_trie is destroyed")
  defp ok!({:error, :out_of_memory}), do: raise(RuntimeError, "HAT_trie: out of memory")
  defp ok!({:error, reason}), do: raise(ArgumentError, "HAT_trie: #{reason}")
  defp ok!(value), do: value

  # NIF stubs, replaced when the library loads.
  defp nif_new(_, _), do: :erlang.nif_error(:not_loaded)
  defp nif_insert(_, _, _), do: :erlang.nif_error(:not_loaded)
  defp nif_update(_, _, _), do: :erlang.nif_error(:not_loaded)
  defp nif_remove(_, _), do: :erlang.nif_error(:not_loaded)
  defp nif_search(_, _), do: :erlang.nif_error(:not_loaded)
  defp nif_get_stats(_), do: :erlang.nif_error(:not_loaded)
  defp nif_get_version(_), do: :erlang.nif_error(:not_loaded)
  defp nif_destroy(_), do: :erlang.nif_error(:not_loaded)
end
