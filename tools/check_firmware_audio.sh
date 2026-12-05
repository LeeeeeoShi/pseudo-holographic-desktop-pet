#!/usr/bin/env sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf "$build_dir"' EXIT
"${CXX:-c++}" -std=c++11 -Wall -Wextra -Werror \
  -I "$root/firmware/host-test/fakes" -I "$root/firmware/src" \
  "$root/firmware/src/audio.cpp" "$root/firmware/host-test/audio.cpp" \
  -o "$build_dir/k10-audio-check"
"$build_dir/k10-audio-check" "$root"/cloud/demo/*.wav
