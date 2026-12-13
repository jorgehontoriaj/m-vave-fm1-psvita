#!/bin/sh
# SPDX-License-Identifier: MIT
# Clones the firmwares FM-1 Vita builds into deps/firmwares, each at the commit pinned in firmwares.lock
# (Felucca with its submodules: its engines and board support; the others build without theirs).
# Already there at that commit: left as it is.
#   scripts/fetch-firmwares.sh [dir]
set -eu
cd "$(dirname "$0")/.."
OUT=${1:-${FIRMWARES:-deps/firmwares}}
mkdir -p "$OUT"
grep -v '^#' firmwares.lock | while read -r name url commit _rest; do
    [ -n "$name" ] || continue
    d="$OUT/$name"
    if [ -d "$d/.git" ] && [ "$(git -C "$d" rev-parse HEAD)" = "$commit" ]; then
        case "$name" in Felucca) git -C "$d" submodule -q update --init ;; esac
        echo "  ok   $name ${commit%"${commit#????????????}"}"
        continue
    fi
    if [ ! -d "$d/.git" ]; then
        git init -q "$d"
        git -C "$d" remote add origin "$url"
    fi
    echo "  get  $name ${commit%"${commit#????????????}"}"
    git -C "$d" fetch -q --depth 1 origin "$commit" 2>/dev/null || git -C "$d" fetch -q origin
    git -C "$d" -c advice.detachedHead=false checkout -q "$commit"
    case "$name" in Felucca) git -C "$d" submodule -q update --init ;; esac
done
echo "firmwares in $OUT"
