#!/usr/bin/env bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    check_toolchains.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Checks every tool the bindings need (to build, test and run the examples) and offers to install what is missing:
#   - system packages with apt-get (asks first; needs sudo),
#   - Zig and the Emscripten SDK into ./.tools (no sudo; neither is usable from apt).
#
#   ./scripts/check_toolchains.sh          check everything, then ask before installing
#   ./scripts/check_toolchains.sh wasm     only what the browser build needs
#   YES=1 ...        install without asking        NO_INSTALL=1 ...   only report
#   DRY_RUN=1 ...    show what would be installed  HAT_TRIE_FAKE_MISSING="php zig" ...  pretend those are missing
cd "$(dirname "$0")/.."
export HAT_ROOT="$PWD"
. ./scripts/tool_env.sh
MODE="${1:-all}"
ZIG_VERSION=0.17.1          # the version the Zig binding is tested with (needs @cImport-free translate-c steps)

have() { command -v "$1" >/dev/null 2>&1; }
major_of() { sed -n "s/^$1 \([0-9]*\).*/\1/p" | head -1; }
version_ge() { [ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -1)" = "$2" ]; }   # version_ge have want

# --- checks: each returns 0 when the toolchain is usable ------------------------------------------------------------
chk_cc()      { have cc || have gcc; }
chk_python()  { have python3; }
chk_pyext()   { have python3-config && [ -f "$(python3 -c 'import sysconfig;print(sysconfig.get_paths()["include"])' 2>/dev/null)/Python.h" ]; }
chk_node()    { have node && have npm; }
chk_nodeext() { have node && { [ -f "$(node -p "require('path').resolve(process.execPath,'../../include/node')" 2>/dev/null)/node_api.h" ] || [ -f /usr/include/node/node_api.h ]; }; }
chk_php()     { have php && php -m 2>/dev/null | grep -qi '^ffi$'; }
chk_phpext()  { have phpize && have php-config; }
chk_go()      { have go && chk_cc; }
chk_rust()    { have cargo && chk_cc; }
chk_java()    { have javac && [ "$(javac -version 2>&1 | major_of javac)" -ge 22 ] 2>/dev/null; }
chk_csharp()  { have dotnet && dotnet --list-sdks 2>/dev/null | grep -q '^1[0-9]\.'; }
chk_elixir()  { have mix && have erl && [ -f "$(erl -noshell -eval 'io:format("~s/erts-~s/include/erl_nif.h",[code:root_dir(),erlang:system_info(version)]),halt().' 2>/dev/null)" ]; }
chk_r()       { have R && have Rscript && { [ -f "$(R RHOME 2>/dev/null)/include/R.h" ] || [ -f /usr/share/R/include/R.h ]; }; }
chk_octave()  { have mkoctfile || have matlab; }
chk_zig()     { have zig && version_ge "$(zig version 2>/dev/null)" "$ZIG_VERSION"; }
# The probe compiles with the flags the real build uses (64-bit memory). A distro Emscripten package ships a frozen
# cache with 32-bit libraries only and fails here, which a plain "hello world" probe would not catch.
chk_wasm()    { have emcc && ( d="$(mktemp -d)"; printf 'int main(void){return 0;}' >"$d/p.c"; { emcc "$d/p.c" -sMEMORY64=2 -o "$d/p.js" || emcc "$d/p.c" -m64 -o "$d/p.js"; } >/dev/null 2>&1; rc=$?; rm -rf "$d"; exit $rc ); }

# --- apt package names (looked up, not guessed, where they differ between releases) ----------------------------------
apt_has() { apt-cache policy "$1" 2>/dev/null | awk '/Candidate:/{print $2}' | grep -qv '(none)'; }
pick()    { for p in "$@"; do apt_has "$p" && { echo "$p"; return; }; done; }
pkgs_cc()      { echo "build-essential"; }
pkgs_python()  { echo "python3"; }
pkgs_pyext()   { echo "python3-dev"; }
pkgs_node()    { echo "nodejs npm"; }
pkgs_nodeext() { pick libnode-dev; }
pkgs_php()     { echo "php-cli $(pick php-ffi)"; }
pkgs_phpext()  { echo "php-dev"; }
pkgs_go()      { echo "golang-go build-essential"; }
pkgs_rust()    { echo "cargo build-essential"; }
pkgs_java()    { pick openjdk-26-jdk-headless openjdk-25-jdk-headless openjdk-24-jdk-headless openjdk-23-jdk-headless openjdk-22-jdk-headless; }
pkgs_csharp()  { pick dotnet-sdk-10.0; }
pkgs_elixir()  { echo "elixir erlang-dev"; }
pkgs_r()       { echo "r-base-core r-base-dev"; }
pkgs_octave()  { echo "octave octave-dev"; }

# --- local installers (into ./.tools, no sudo) -----------------------------------------------------------------------
desc_zig()  { echo "Zig $ZIG_VERSION into ./.tools (python venv + pip install ziglang==$ZIG_VERSION; small)"; }
install_zig() {
  mkdir -p .tools/bin
  python3 -m venv .tools/venv || return 1
  .tools/venv/bin/pip install --quiet "ziglang==$ZIG_VERSION" || return 1
  printf '#!/bin/sh\nexec "%s/.tools/venv/bin/python" -m ziglang "$@"\n' "$PWD" > .tools/bin/zig
  chmod +x .tools/bin/zig
}
desc_wasm() { echo "Emscripten SDK into ./.tools/emsdk (git clone + emsdk install latest; several hundred MB download)"; }
install_wasm() {            # the official route: https://github.com/emscripten-core/emsdk
  mkdir -p .tools
  [ -d .tools/emsdk ] || git clone https://github.com/emscripten-core/emsdk.git .tools/emsdk || return 1
  ( cd .tools/emsdk && ./emsdk install latest && ./emsdk activate latest ) || return 1
}

case "$MODE" in
  wasm) LANGS="wasm" ;;
  *)    LANGS="cc python pyext node nodeext php phpext go rust java csharp elixir r octave zig wasm" ;;
esac
declare -A LABEL=([cc]="C compiler (build-essential)" [python]="Python" [pyext]="Python.h (fast extension)" [node]="Node.js"
                  [nodeext]="Node headers (fast addon)" [php]="PHP (+ ext-ffi)" [phpext]="php-dev (fast extension)"
                  [go]="Go (+ gcc)" [rust]="Rust (+ gcc)" [java]="Java 22+ JDK" [csharp]=".NET 10 SDK"
                  [elixir]="Elixir (+ erlang-dev)" [r]="R (+ r-base-dev)" [octave]="MATLAB or Octave (+ mkoctfile)"
                  [zig]="Zig $ZIG_VERSION+" [wasm]="Emscripten (64-bit memory)")
declare -A NOTE=([cc]="nothing can be built" [pyext]="Python falls back to ctypes (about 6x slower)"
                 [nodeext]="Node falls back to koffi (about 2x slower)" [phpext]="PHP falls back to ext-ffi (about 3x slower)"
                 [java]="no bindings/java/dist/hat_trie.jar" [octave]="no MATLAB/Octave MEX file (build.m builds it inside MATLAB)"
                 [wasm]="no browser build")
trap 'if [ $? -eq 0 ] && [ "$MODE" = all ] && ! chk_cc; then echo "error: a C compiler is required (install build-essential)"; exit 1; fi' EXIT

missing=()
printf '%-32s %s\n' "toolchain" "status"
for l in $LANGS; do
  if [[ " $HAT_TRIE_FAKE_MISSING " != *" $l "* ]] && "chk_$l"; then printf '%-32s ok\n' "${LABEL[$l]}"
  else printf '%-32s MISSING  %s\n' "${LABEL[$l]}" "${NOTE[$l]:-its tests and example are skipped}"; missing+=("$l"); fi
done
[ ${#missing[@]} -eq 0 ] && exit 0

# --- plan ----------------------------------------------------------------------------------------------------------------
apt_want=(); local_want=(); unavailable=()
for l in "${missing[@]}"; do
  if declare -F "install_$l" >/dev/null; then
    local_want+=("$l")
    have python3 || apt_want+=(python3)
    if [ "$l" = zig ] && ! python3 -c 'import venv, ensurepip' 2>/dev/null; then apt_want+=(python3-venv); fi
    if [ "$l" = wasm ]; then have git || apt_want+=(git); fi
  else
    p="$("pkgs_$l")"
    [ -z "${p// }" ] && unavailable+=("${LABEL[$l]}") || apt_want+=($p)
  fi
done
apt_pkgs=()
if have apt-get; then
  for pk in $(printf '%s\n' "${apt_want[@]}" | sort -u); do
    if apt_has "$pk"; then apt_pkgs+=("$pk"); else unavailable+=("apt package $pk"); fi
  done
elif [ ${#apt_want[@]} -gt 0 ]; then
  echo; echo "Not an apt-based system: install these with your package manager: ${apt_want[*]}"
fi

echo
[ ${#apt_pkgs[@]} -gt 0 ] && echo "  apt-get install ${apt_pkgs[*]}      (uses sudo)"
for l in "${local_want[@]}"; do echo "  $("desc_$l")"; done
[ ${#unavailable[@]} -gt 0 ] && echo "  not available on this system, install manually: ${unavailable[*]}"
[ ${#apt_pkgs[@]} -eq 0 ] && [ ${#local_want[@]} -eq 0 ] && exit 0

if [ -n "$NO_INSTALL" ] || { [ -z "$YES" ] && [ ! -t 0 ]; }; then
  echo; echo "Not installing (non-interactive or NO_INSTALL set); continuing without them. Run ./scripts/check_toolchains.sh to install."; exit 0
fi
if [ -z "$YES" ]; then
  echo
  read -r -p "Install all of the above now? [y/N] " ans
  case "$ans" in y|Y|yes|YES) ;; *) echo "Not installing; continuing without them."; exit 0 ;; esac
fi

# --- install -----------------------------------------------------------------------------------------------------------------
if [ ${#apt_pkgs[@]} -gt 0 ]; then
  SUDO=""; [ "$(id -u)" -ne 0 ] && { have sudo && SUDO="sudo" || echo "need root or sudo for apt-get; skipping the system packages"; }
  if [ "$(id -u)" -eq 0 ] || [ -n "$SUDO" ]; then
    if [ -n "$DRY_RUN" ]; then $SUDO apt-get -s install "${apt_pkgs[@]}" | grep -E '^Inst ' | head -20
    else $SUDO apt-get update -qq && $SUDO apt-get install -y "${apt_pkgs[@]}" || echo "apt-get failed; continuing"; fi
  fi
fi
for l in "${local_want[@]}"; do
  if [ -n "$DRY_RUN" ]; then echo "would install: $("desc_$l")"; continue; fi
  echo "Installing: $("desc_$l")"
  "install_$l" && echo "  done" || echo "  FAILED: could not install $l (see the messages above); that binding will be skipped"
done

# --- re-check what was missing ---------------------------------------------------------------------------------------------
. ./scripts/tool_env.sh
echo; printf '%-32s %s\n' "toolchain" "after install"
for l in "${missing[@]}"; do
  if "chk_$l"; then printf '%-32s ok\n' "${LABEL[$l]}"; else printf '%-32s STILL MISSING  %s\n' "${LABEL[$l]}" "${NOTE[$l]:-its tests and example are skipped}"; fi
done
exit 0
