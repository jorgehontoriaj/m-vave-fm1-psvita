#!/bin/sh
# SPDX-License-Identifier: MIT
# FM-1 Vita build.
#
#   ./build.sh vita      build/vita/fm1vita.vpk: the app and its built-in (MIT) firmwares
#   ./build.sh plugins   build/plugins/out/*.suprx: the GPL firmwares, as plugins (and a qemu test for each)
#   ./build.sh host      build/host/host_test: the desktop test (WAVs, screenshots, knob checks)
#   ./build.sh armtest   build/armtest/arm_test: the VPK's ARM objects under qemu-arm
#
# Before: scripts/setup-toolchain.sh (vita-toolchain, stubs, vita-headers into deps/vita) and
# scripts/fetch-firmwares.sh (the firmwares, at the commits in firmwares.lock, into deps/firmwares).
#
# Variables: CORES (the built-in cores), PLUGINS (the plugins), DEPS (default deps), FIRMWARES (default
# $DEPS/firmwares), VITA (default $DEPS/vita), TITLE_ID, VERSION, J (parallel jobs).
#
# The Vita and qemu builds use arm-none-eabi-gcc with newlib (Debian/Ubuntu: gcc-arm-none-eabi,
# libnewlib-arm-none-eabi, libstdc++-arm-none-eabi-newlib): Thumb-2, Cortex-A9, NEON, hard float, as VitaSDK does.
#
# Adding a core: docs/PORTING.md.
set -eu
TARGET=${1:-vita}
PLUGINS=${PLUGINS:-"lunargpl felucca x0x tribe skiff maku"}                  # the plugins "./build.sh plugins" builds (cores of their own, .suprx)
CORES=${CORES:-"lunar quod halflight midnight untrue voicemail worntape tone diag"}
DEPS=${DEPS:-deps}
need() { [ -d "$1" ] || { echo "build.sh: $1 is missing: run $2 first" >&2; exit 1; }; }
FIRMWARES=${FIRMWARES:-$DEPS/firmwares}
need "$FIRMWARES/quod" scripts/fetch-firmwares.sh
QUOD=$(cd "$FIRMWARES/quod" && pwd)
LUNAR=$(cd "$FIRMWARES/lunar-modulator" && pwd)
FM1BASE=$(cd "$FIRMWARES/fm1-base" && pwd)
HAUNTED=$(cd "$FIRMWARES/haunted-fm1" && pwd)
FW2=$(cd "$FIRMWARES" && pwd)                   # the Felucca family (Felucca, fm1-x0x, fm1-tribe, skiff, maku)
VITA=${VITA:-$DEPS/vita}
case "${1:-vita}" in vita|plugins) need "$VITA/sdk/bin" scripts/setup-toolchain.sh ;; esac
VITA=$(cd "$VITA" 2>/dev/null && pwd || echo "$VITA")
TITLE_ID=${TITLE_ID:-FMVT00001}
VERSION=${VERSION:-02.20}
HERE=$(pwd)
J=${J:-2}

# ---- the target's compilers and flags
case "$TARGET" in
host)
    B=build/host; CC=${HOSTCC:-cc}; CXX=${HOSTCXX:-c++}; LD=ld; OBJCOPY=objcopy
    CF="-O2 -Wall -Wno-unused-function"
    LUNAR_EXTRA=""
    ;;
vita|armtest|plugins)
    B=build/$TARGET; CC=arm-none-eabi-gcc; CXX=arm-none-eabi-g++; LD=arm-none-eabi-ld; OBJCOPY=arm-none-eabi-objcopy
    # -fno-optimize-sibling-calls: no tail calls. A Thumb tail call (b.w) to a system function (ARM, an import
    # stub) goes through a linker veneer, but the Vita's loader re-applies the branch's relocation straight to
    # the stub and the veneer is skipped: ARM code run as Thumb, a crash (C2-12828-1). Checked after linking.
    ARCH="-mcpu=cortex-a9 -mthumb -mfloat-abi=hard -mfpu=neon -ffunction-sections -fdata-sections"
    ARCH="$ARCH -fno-optimize-sibling-calls -include $HERE/cores/lunar/vita_prelude.h"
    CF="-O2 -Wall -Wno-unused-function $ARCH"
    LUNAR_EXTRA="$ARCH -D_GNU_SOURCE"
    ;;
*) echo "build.sh: vita, plugins, host or armtest" >&2; exit 2 ;;
esac
mkdir -p $B/obj

# ---- the cores: sources, include dirs, objects built elsewhere
EXTRA_OBJS=""
NEEDS_CXX=0
core_quod() { SRCS="$SRCS cores/quod/core_quod.c $QUOD/engine/quod_slot0.c"; INC="$INC -I$QUOD/engine -I$QUOD/src"; }
core_tone() { SRCS="$SRCS cores/tone/core_tone.c"; }
core_diag() { SRCS="$SRCS cores/diag/core_diag.c"; }
core_lunar() { lunar_build 0; }
core_lunargpl() { lunar_build 1; }               # (a plugin: GPL)
lunar_build() {
    # Lunar Modulator's app and engines, with its own makefiles; its GPL switch $1 (0: nothing GPL built in)
    LB=$HERE/$B/lunar$1
    LMK="make -s -C $LUNAR/engines -f Makefile -f $LUNAR/sim/web/mk/sim.mk SIM=$LUNAR/sim/web BUILD=$LB FM1_GPL_MODS=$1"
    printf 'fm1vita-objs:\n\t@echo $(SIM_APP_OBJ) $(SIM_ENGINE_OBJ) $(SIM_META_OBJ)\n' > $HERE/$B/objs.mk
    LOBJS=$($LMK -f $HERE/$B/objs.mk fm1vita-objs)
    $LMK CC="$CC" CXX="$CXX" OPT=-O2 EXTRA="$LUNAR_EXTRA" -j$J $LOBJS
    EXTRA_OBJS="$EXTRA_OBJS $LOBJS"
    SRCS="$SRCS cores/lunar/core_lunar.c"
    [ "$1" = 1 ] && DEFS="$DEFS -DLUNAR_GPL"
    INC="$INC -I$LUNAR/sim/web/src -I$LUNAR/engines/include -I$LUNAR/engines/mod -I$LUNAR/engines/state -I$LB/gen"
    NEEDS_CXX=1
}

# an fm1-base app (cores/fm1base/plat_vita.c): its app.c and engine with the platform in one object, linked on its
# own, only fw_core_<id> left global (every app defines app_init, app_render ...)
fm1base_app() {                                 # id dir name about sel alg pre (the parameters SELECT, ALGORITHM,
    id=$1; dir=$2                               # PRESETS turn: P_* names of its EN_PARAMS, shown on the panel's knobs)
    PARS="-DFB_PAR_SEL=$5 -DFB_PAR_ALG=$6 -DFB_PAR_PRE=$7"
    mkdir -p $B/fb/$id $B/gen
    [ -f $B/gen/felucca_font.h ] || python3 $FM1BASE/tools/gen_font.py $B/gen/felucca_font.h >/dev/null
    FI="-std=gnu99 -Wno-unused-function -Wno-unused-variable -Isrc -I$FM1BASE/include -I$FM1BASE/device -I$B/gen"
    FI="$FI -I$HAUNTED/lib -I$dir -I$dir/dsp"
    $CC $CF $FI -DFB_ID=$id -DFB_NAME="\"$3\"" -DFB_AUTHOR="\"David Ryan\"" -DFB_LICENCE="\"MIT (+ fm1-base, MPL-2.0)\"" \
        -DFB_ABOUT="\"$4\"" $PARS -c cores/fm1base/plat_vita.c -o $B/fb/$id/plat.o
    for f in $dir/dsp/*.c; do $CC $CF $FI -c $f -o $B/fb/$id/$(basename $f .c).o; done
    $LD -r -o $B/fb/$id.r.o $B/fb/$id/*.o
    $OBJCOPY --keep-global-symbol=fw_core_$id $B/fb/$id.r.o $B/fb/$id.o
    EXTRA_OBJS="$EXTRA_OBJS $B/fb/$id.o"
}
core_halflight() { fm1base_app halflight $HAUNTED/firmware/half-light "Half-Light" "Haunted: harmony as weather, chords that move under a pressure that builds and breaks." P_PRESSURE P_CLIMATE P_VOICE; }
core_midnight() { fm1base_app midnight $HAUNTED/firmware/midnight-route "Midnight Route" "Haunted: a song with a shape before notes, a route of 16 stations." P_STATION P_SHAPE P_CITY; }
core_untrue() { fm1base_app untrue $HAUNTED/firmware/untrue-step "Untrue Step" "Haunted: garage with no grid; drums that leave and come back changed." P_SHUFFLE P_GROOVE P_KIT; }
core_voicemail() { fm1base_app voicemail $HAUNTED/firmware/voicemail "Voicemail" "Haunted: a voice that almost says something; chopped formant vocals." P_PITCH P_SINGER P_BOOK; }
core_worntape() { fm1base_app worntape $HAUNTED/firmware/worn-tape "Worn Tape" "Haunted: a loop you play once, worn out pass by pass." P_AGE P_MEDIUM P_INSTR; }

# a Felucca-family firmware (cores/felucca/core_felucca.c): its browser build in one object, linked on its own,
# only fw_core_<id> left global. Its generated headers (fonts, tables, samples) come from its own generators,
# run once into build/fe-gen/<dir> (tools/fe_gen.py); tools/fe_patch.py copies its tree there with the knob hooks.
felucca_app() {                                 # id dir web-file defines name author about [more units]
    id=$1; d=$FW2/$2; G=$HERE/build/fe-gen/$2
    if [ ! -f $G/.done ]; then
        mkdir -p $G
        python3 tools/fe_gen.py $d $G
        [ -f $d/tools/gen_mk_fonts.py ] && python3 $d/tools/gen_mk_fonts.py $G/ui_fonts_mk.h >/dev/null
        touch $G/.done
    fi
    if [ ! -f $G/tree/FE_PATCH.txt ] || [ tools/fe_patch.py -nt $G/tree/FE_PATCH.txt ]; then
        python3 tools/fe_patch.py $d $G/tree > /dev/null      # (a copy with the knob-card hooks; the repo stays as cloned)
    fi
    d=$G/tree
    V=$(sed -n 's/^#define FELUCCA_VERSION "\([^"]*\)".*/\1/p' $d/firmware/src/felucca.c 2>/dev/null | head -n 1)
    mkdir -p $B/fe
    FI="-std=gnu99 -w -I$HERE/src -I$G -I$d/firmware/src -I$d/firmware/src/dsp -I$d/firmware/hal -I$d/firmware/bsp/chip"
    FI="$FI -I$d/firmware/bsp/boards/fm1 -I$d/host -include $HERE/cores/felucca/fe_hooks.h"
    $CC $CF $FI "-DFELUCCA_VERSION=\"${V:-DEV}\"" "-DX0X_VERSION=\"DEV\"" $4 -DFE_WEB="\"$d/web/emu/$3\"" -DFE_ID=$id \
        -DFE_NAME="\"$5\"" -DFE_AUTHOR="\"$6\"" -DFE_LICENCE="\"GPL-3.0\"" -DFE_ABOUT="\"$7\"" \
        -c cores/felucca/core_felucca.c -o $B/fe/$id.c.o
    EXTRA_FE=""
    for f in ${8:-}; do                             # (the units its browser build compiles beside the web file)
        $CC $CF $FI -DX0X_HOST $4 -c $d/$f -o $B/fe/$id.$(echo $f | tr '/' '_').o
        EXTRA_FE="$EXTRA_FE $B/fe/$id.$(echo $f | tr '/' '_').o"
    done
    $LD -r -o $B/fe/$id.r.o $B/fe/$id.c.o $EXTRA_FE
    $OBJCOPY --keep-global-symbol=fw_core_$id $B/fe/$id.r.o $B/fe/$id.o
    EXTRA_OBJS="$EXTRA_OBJS $B/fe/$id.o"
}
core_felucca() { felucca_app felucca Felucca felucca_web.c "-DFE_SELMODE -DFE_KNOBS=\"knobs_felucca.h\"" "Felucca" "Leo Kuroshita (Hugelton)" "13 engines, 4 tracks, 64-step sequencer, song mode, mod matrix: the firmware the rest grew from."; }
core_x0x() { felucca_app x0x fm1-x0x x0x_web.c "-DX0X_HOST -DX0X_WEB -DFE_STORE -DFE_KNOBS=\"knobs_x0x.h\"" "X0X" "Charles Vestal" "ReBirth-style groovebox: TR-909, TR-808, two TB-303s with acid generators, a breakbeat slicer." \
    "firmware/src/dsp/drum909.c firmware/src/dsp/drum808.c firmware/src/dsp/bass303.c firmware/src/dsp/breaks.c firmware/src/dsp/fxbus.c firmware/src/dsp/master.c firmware/src/seq/sequencer.c firmware/src/seq/tb3po.c firmware/src/seq/pattern.c firmware/src/seq/motion.c firmware/src/app/engine.c"; }
core_tribe() { felucca_app tribe fm1-tribe tribe_web.c "-DX0X_HOST -DTRIBE_WEB -DFE_STORE -DFE_KNOBS=\"knobs_tribe.h\"" "TRIBE" "apiel" "Ten-track groovebox: kicks, 909 and 808 voices and a 303 on any track, 16 clips a track, scatter FX." \
    "firmware/src/dsp/drum909.c firmware/src/dsp/drum808.c firmware/src/dsp/acid.c firmware/src/dsp/lead.c firmware/src/dsp/fm4.c firmware/src/dsp/noise.c firmware/src/dsp/tribe_syn.c firmware/src/dsp/cycle.c firmware/src/dsp/svf.c firmware/src/dsp/master.c firmware/src/tribe/engine.c firmware/src/tribe/mfx.c firmware/src/tribe/scatter.c firmware/src/tribe/engines.c firmware/src/dsp/kicks.c firmware/src/tribe/project.c firmware/src/tribe/store.c"; }
core_skiff() { felucca_app skiff skiff felucca_web.c "-DFE_SKIFF -DFE_KNOBS=\"knobs_felucca.h\"" "Skiff" "illuminus5" "Six-track groovebox: 14 engines, 143 sounds, chords, ratchets, trig conditions, parameter locks."; }
core_maku() { felucca_app maku maku felucca_web.c "-DMK_STYLES -DFE_KNOBS=\"knobs_maku.h\"" "MAKU" "okumurari2" "Always-on ambience machine: a new in-key world each boot, for DJ interludes."; }

SRCS="src/ui.c $B/cores_gen.c"
INC="-Isrc -I$QUOD/gen"                         # (the panel's font: Quod's gen/quod_font.h, Terminus, OFL)
DEFS=""
if [ "$TARGET" = plugins ]; then                # each plugin: its core, plugin_main.c and its own newlib, a module
    BASE_INC="$INC"
    mkdir -p $B/out
    for p in $PLUGINS; do
        SRCS=""; INC="$BASE_INC"; DEFS=""; EXTRA_OBJS=""
        core_$p
        PO=$B/$p; mkdir -p $PO/obj
        OBJS=""
        for f in src/plugin_main.c src/newlib_glue.c $SRCS; do
            o=$PO/obj/$(echo "$f" | sed "s|$HERE/||; s|/|_|g; s|\.c$|.o|")
            $CC $CF $DEFS -DFW_PLUGIN_CORE=fw_core_$p $INC -c "$f" -o "$o"
            OBJS="$OBJS $o"
        done
        $CXX $CF -nostartfiles -T vita.ld -Wl,-e,module_start -Wl,-q -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
            -Wl,--undefined=module_start -Wl,--undefined=module_stop -o $PO/$p.elf $OBJS $EXTRA_OBJS \
            -lstdc++ -lm -lc -lgcc
        # the same objects on ARM Linux, for qemu-arm: the contract and the core (tests/plugin_test.c)
        $CC $CF -c tests/plugin_test.c $INC -o $PO/plugin_test.o
        $CXX $CF -nostartfiles -static -Wl,-e,_start -Wl,--defsym=__bss_end=__bss_end__ -o $PO/plugin_test $PO/plugin_test.o $OBJS $EXTRA_OBJS \
            -lstdc++ -lm -lc -lgcc
        U=$(llvm-nm -u $PO/$p.elf | awk '{print $2}' | grep -v '^$' || true)
        if [ -n "$U" ]; then echo "error: plugin $p needs symbols nobody gives it: $U" >&2; exit 1; fi
        printf 'FM1V_%s:\n  attributes: 0\n  version:\n    major: 1\n    minor: 1\n  main:\n    start: module_start\n    stop: module_stop\n' "$p" > $PO/module.yml
        $VITA/sdk/bin/vita-elf-create -n -e $PO/module.yml $PO/$p.elf $PO/$p.velf >/dev/null
        $VITA/sdk/bin/vita-make-fself -s $PO/$p.velf $B/out/$p.suprx >/dev/null
        echo "built $B/out/$p.suprx ($(wc -c < $B/out/$p.suprx) bytes)"
    done
    exit 0
fi

for c in $CORES; do
    core_$c
done
{                                               # the menu's list, in CORES's order
    echo '/* generated by build.sh: the cores built in, in the menu order */'
    echo '#include "fw.h"'
    for c in $CORES; do echo "extern const fw_core_t fw_core_$c;"; done
    echo 'const fw_core_t *const FW_CORES[] = {'
    for c in $CORES; do echo "    &fw_core_$c,"; done
    echo '    0,'
    echo '};'
    echo 'const int FW_CORE_COUNT = (int)(sizeof FW_CORES / sizeof FW_CORES[0]) - 1;'
} > $B/cores_gen.c

compile() {                                     # compile the files given into $B/obj, echo the objects
    for f in "$@"; do
        o=$B/obj/$(echo "$f" | sed "s|$HERE/||; s|/|_|g; s|\.c$|.o|")
        $CC $CF $EXTRAF $DEFS $INC -c "$f" -o "$o"
        echo "$o"
    done
}

if [ "$TARGET" = host ]; then
    EXTRAF=""
    OBJS=$(compile tests/host_test.c $SRCS)
    $CXX -O2 -o $B/host_test $OBJS $EXTRA_OBJS -lm
    echo "built $B/host_test (cores: $CORES)"
    exit 0
fi

if [ "$TARGET" = armtest ]; then                # the same objects on ARM Linux, for qemu-arm (tests/arm_test.c)
    EXTRAF=""
    OBJS=$(compile tests/arm_test.c src/newlib_glue.c $SRCS)
    $CXX $CF -nostartfiles -static -Wl,-e,_start -o $B/arm_test $OBJS $EXTRA_OBJS -lstdc++ -lm -lc -lgcc
    echo "built $B/arm_test (run: qemu-arm -cpu cortex-a9 $B/arm_test)"
    exit 0
fi

# ---- the VPK
EXTRAF="-I$VITA/vita-headers/include"
OBJS=$(compile src/main_vita.c src/newlib_glue.c $SRCS)
$CXX $CF -nostartfiles -T vita.ld -Wl,-q -Wl,--gc-sections -Wl,--no-warn-rwx-segments -o $B/fm1vita.elf \
    $OBJS $EXTRA_OBJS -L$VITA/sdk/lib \
    -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub \
    -lSceAudio_stub -lSceIofilemgr_stub -lSceSysmem_stub -lScePower_stub -lSceProcessmgr_stub \
    -lstdc++ -lm -lc -lgcc

# no Thumb branch (b.w / b<cond>.w) may reach an import stub (see -fno-optimize-sibling-calls above)
STUBS=$(llvm-readelf -sW $B/fm1vita.elf | awk '$8 ~ /^sce/ {print $8}' | sort -u)
BAD=$(llvm-readelf -rW $B/fm1vita.elf | awk '$3 ~ /R_ARM_THM_JUMP(24|19)/ {print $5}' | sort -u | grep -xF "$STUBS" || true)
if [ -n "$BAD" ]; then echo "error: Thumb branches straight to system functions (would crash on the Vita): $BAD" >&2; exit 1; fi

mkdir -p $B/vpk/sce_sys
$VITA/sdk/bin/vita-elf-create $B/fm1vita.elf $B/fm1vita.velf >/dev/null
$VITA/sdk/bin/vita-make-fself -s $B/fm1vita.velf $B/vpk/eboot.bin >/dev/null
$VITA/sdk/bin/vita-mksfoex -s TITLE_ID=$TITLE_ID -s APP_VER=$VERSION "FM-1 Vita" $B/vpk/sce_sys/param.sfo
cp -r sce_sys/. $B/vpk/sce_sys/
( cd $B/vpk && $VITA/sdk/bin/vita-pack-vpk -s sce_sys/param.sfo -b eboot.bin \
    $(find sce_sys -type f ! -name param.sfo | sed 's|.*|-a &=&|' | tr '\n' ' ') ../fm1vita.vpk >/dev/null )
echo "built $B/fm1vita.vpk ($(wc -c < $B/fm1vita.vpk) bytes; cores: $CORES)"
