#
# Project: HAT-trie NG
# Version: 1.0
# File:    mix.exs
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

defmodule Mix.Tasks.Compile.HatTrieNif do
  @moduledoc false
  # Builds the NIF with the system C compiler (`make` in this directory). No Hex dependencies needed.
  use Mix.Task.Compiler

  @impl true
  def run(_args) do
    {out, status} = System.cmd("make", [], stderr_to_stdout: true)
    if status != 0, do: Mix.raise("building the hat_trie NIF failed:\n" <> out)
    {:ok, []}
  end
end

defmodule HatTrie.MixProject do
  use Mix.Project

  def project do
    # Mix links priv/ into _build only if it exists when the build starts; the NIF is built into it.
    File.mkdir_p!("priv")

    [
      app: :hat_trie,
      version: "0.1.0",
      elixir: "~> 1.13",
      compilers: [:hat_trie_nif | Mix.compilers()],
      deps: []
    ]
  end

  def application, do: [extra_applications: [:logger]]
end
