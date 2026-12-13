#!/bin/sh
# SPDX-License-Identifier: MIT
# Builds what FM-1 Vita needs from VitaSDK, without the full SDK, into deps/vita:
#   - vita-toolchain's host tools (vita-elf-create, vita-make-fself, vita-mksfoex, vita-pack-vpk, vita-libs-gen-2)
#     in deps/vita/sdk/bin, against libelf 0.8.13 (VitaSDK's patch: sizeof(long long) = 8);
#   - vita-headers (the system's headers and its NID database);
#   - the import stubs the app links (libSce*_stub.a) in deps/vita/sdk/lib, assembled with llvm-mc.
# The C compiler is the system's arm-none-eabi-gcc with newlib (see the README).
#
#   scripts/setup-toolchain.sh [dir]
#
# Debian/Ubuntu packages: build-essential cmake autoconf automake libtool pkg-config libyaml-dev libzip-dev zlib1g-dev llvm git
set -eu
cd "$(dirname "$0")/.."
OUT=$(mkdir -p "${1:-deps/vita}" && cd "${1:-deps/vita}" && pwd)
J=${J:-$(nproc 2>/dev/null || echo 2)}

# the commits FM-1 Vita was built and tested with
TOOLCHAIN_REPO=https://github.com/vitasdk/vita-toolchain;  TOOLCHAIN_COMMIT=c7abb4a
HEADERS_REPO=https://github.com/vitasdk/vita-headers;      HEADERS_COMMIT=c00157c
LIBELF_REPO=https://github.com/Distrotech/libelf;         LIBELF_COMMIT=7e0b504
# the system libraries the app imports (their stub libraries, built from vita-headers' database)
STUBS="SceAppMgr SceAudio SceCtrl SceDisplay SceIofilemgr SceKernelThreadMgr SceLibKernel SceLibc ScePower
SceProcessmgr SceSysmem SceTouch"

clone() {   # dir repo commit
    if [ ! -d "$1/.git" ]; then git clone -q "$2" "$1"; fi
    git -C "$1" -c advice.detachedHead=false checkout -q "$3"
}

echo "libelf 0.8.13"
clone "$OUT/src/libelf" "$LIBELF_REPO" "$LIBELF_COMMIT"
if [ ! -f "$OUT/deps/lib/libelf.a" ]; then
    ( cd "$OUT/src/libelf"
      sed -i 's/AC_CHECK_SIZEOF(long long,0)/AC_CHECK_SIZEOF(long long,8)/' configure.in
      autoreconf -fi >/dev/null 2>&1 || autoconf
      ./configure -q --prefix="$OUT/deps" --disable-shared --disable-nls >/dev/null
      make -s -j"$J" >/dev/null && make -s install >/dev/null )
fi

echo "vita-toolchain"
clone "$OUT/src/vita-toolchain" "$TOOLCHAIN_REPO" "$TOOLCHAIN_COMMIT"
git -C "$OUT/src/vita-toolchain" submodule -q update --init --recursive
if [ ! -x "$OUT/sdk/bin/vita-pack-vpk" ]; then
    mkdir -p "$OUT/src/vita-toolchain/build"
    ( cd "$OUT/src/vita-toolchain/build"
      cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$OUT/sdk" \
          -DCMAKE_PREFIX_PATH="$OUT/deps" -Dlibelf_INCLUDE_DIR="$OUT/deps/include/libelf" \
          -Dlibelf_LIBRARY="$OUT/deps/lib/libelf.a" >/dev/null
      # (libelf.h includes <libelf/sys_elf.h>: the folder above its own, which the toolchain's cmake leaves out)
      CPATH="$OUT/deps/include" make -s -j"$J" >/dev/null 2>&1 && make -s install >/dev/null )
fi

echo "vita-headers"
clone "$OUT/vita-headers" "$HEADERS_REPO" "$HEADERS_COMMIT"

echo "stubs"
mkdir -p "$OUT/stubs" "$OUT/sdk/lib"
[ -f "$OUT/stubs/makefile" ] || "$OUT/sdk/bin/vita-libs-gen-2" -yml="$OUT/vita-headers/db" -output="$OUT/stubs" >/dev/null
for lib in $STUBS; do
    a="$OUT/sdk/lib/lib${lib}_stub.a"
    [ -f "$a" ] && continue
    objs=$(sed -n "s/^${lib}_OBJS = //p" "$OUT/stubs/makefile")
    [ -n "$objs" ] || { echo "  no stubs for $lib" >&2; exit 1; }
    ( cd "$OUT/stubs"
      for o in $objs; do
          [ -f "$o" ] || llvm-mc -triple=armv7a-none-eabi -filetype=obj --defsym=GEN_WEAK_EXPORTS=0 "${o%.o}.S" -o "$o"
      done
      llvm-ar rcs "$a" $objs )
done
echo "toolchain in $OUT"
