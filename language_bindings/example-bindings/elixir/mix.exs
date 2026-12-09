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

defmodule Example.MixProject do
  use Mix.Project

  def project do
    [app: :example, version: "0.1.0", elixir: "~> 1.13", deps: deps()]
  end

  defp deps do
    # Copy bindings/elixir/ (mix.exs, lib/, c_src/ and Makefile) into your project, or point at it like this.
    # Mix builds the NIF with your C compiler the first time (needs make, cc and erlang-dev).
    [{:hat_trie, path: "../../bindings/elixir"}]
  end
end
