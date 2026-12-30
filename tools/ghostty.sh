#!/bin/sh
# Builds Ghostty's terminal library into build/ghostty. Needs git and Zig 0.17.
# GHOSTTY_SRC=folder: use sources you already have. ZIG_FLAGS: more options for zig build.
set -e
commit=67edd20a0292629da7e01b64973de19d356df487
cd "$(dirname "$0")/.."
out=$PWD/build/ghostty
src=${GHOSTTY_SRC:-$out/src}
command -v "${ZIG:-zig}" >/dev/null || { echo "Zig 0.17 is needed to build the terminal: https://ziglang.org" >&2; exit 1; }
if [ -z "$GHOSTTY_SRC" ] && [ "$(git -C "$src" rev-parse HEAD 2>/dev/null)" != "$commit" ]; then
  rm -rf "$src"
  mkdir -p "$src"
  git -C "$src" init -q
  git -C "$src" fetch -q --depth 1 https://github.com/ghostty-org/ghostty.git "$commit"
  git -C "$src" checkout -q FETCH_HEAD
fi
cd "$src"
"${ZIG:-zig}" build -Demit-lib-vt=true -Doptimize=ReleaseFast -Dcpu=baseline -p "$out" $ZIG_FLAGS
cp LICENSE "$out/"
[ -n "$GHOSTTY_SRC" ] || rm -rf "$src"
touch "$out/lib/libghostty-vt.a"
