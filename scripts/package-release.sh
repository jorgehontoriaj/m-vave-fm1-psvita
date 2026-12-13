#!/bin/sh
# SPDX-License-Identifier: MIT
# Packs a release into dist/ from what ./build.sh vita and ./build.sh plugins built:
#   fm1vita-<ver>.vpk               the app
#   fm1vita-plugins-<ver>.zip       the plugins (.suprx), how to install them, their licences and notices
#   fm1vita-plugins-src-<ver>.zip   the plugins' complete corresponding source (GPL-3.0 section 6)
#   SHA256SUMS
#   scripts/package-release.sh [version]     (default: the VERSION in build.sh)
set -eu
cd "$(dirname "$0")/.."
VER=${1:-$(sed -n 's/^VERSION=\${VERSION:-\([0-9.]*\)}/\1/p' build.sh)}
FIRMWARES=${FIRMWARES:-deps/firmwares}
[ -f build/vita/fm1vita.vpk ] || { echo "no build/vita/fm1vita.vpk: ./build.sh vita first" >&2; exit 1; }
[ -d build/plugins/out ] || { echo "no build/plugins/out: ./build.sh plugins first" >&2; exit 1; }
rm -rf dist && mkdir -p dist/stage/plugins/licencias dist/stage/src/firmwares

cp build/vita/fm1vita.vpk "dist/fm1vita-$VER.vpk"

# the plugins
P=dist/stage/plugins
cp build/plugins/out/*.suprx packaging/plugins/LEEME.txt $P/
cp licenses/GPL-3.0.txt $P/
{
    echo "FM-1 Vita $VER: plugins, their sources and licences"
    echo "==================================================="
    echo
    echo "Each plugin is built from the firmware below, at that commit, with FM-1 Vita's adapter (cores/)."
    echo
    grep -v '^#' firmwares.lock | while read -r name url commit licence built; do
        case "$built" in *plugin*) printf '%-16s %s @ %s\n' "$name" "$url" "$commit" ;; esac
    done
    echo
    echo "lunargpl.suprx is lunar-modulator built with FM1_GPL_MODS=1; the others come from the Felucca family."
    echo "FM-1 Vita's changes to those firmwares: only the FE_CARD / FE_CARD_CLEAR / FE_FOOT calls (tools/fe_patch.py),"
    echo "listed in each tree's FE_PATCH.txt in the source package."
} > $P/NOTICE-plugins.txt
for r in Felucca fm1-x0x fm1-tribe skiff maku lunar-modulator; do
    d=$FIRMWARES/$r; o=$P/licencias/$r
    mkdir -p $o
    for f in LICENSING.md LICENSE LICENSE.md COPYING; do [ -f $d/$f ] && cp $d/$f $o/; done
    [ -d $d/LICENSES ] && cp -r $d/LICENSES $o/
    find $d/assets -name 'ATTRIBUTION*.txt' 2>/dev/null | while read -r f; do
        cp "$f" "$o/$(basename "$(dirname "$f")")-$(basename "$f")"
    done
done
( cd dist/stage && zip -qr "../fm1vita-plugins-$VER.zip" plugins )

# their complete corresponding source
S=dist/stage/src
git archive --format=tar --prefix=fm1-vita/ HEAD | tar -x -C $S
for r in Felucca fm1-x0x fm1-tribe skiff maku; do
    mkdir -p $S/firmwares/$r
    ( cd build/fe-gen/$r && tar -cf - --exclude=.done --exclude=tree/docs --exclude=tree/design . ) | tar -x -C $S/firmwares/$r
done
( cd $FIRMWARES && tar -cf - --exclude=.git lunar-modulator ) | tar -x -C $S/firmwares
cat > $S/README.txt <<TXT
FM-1 Vita $VER: the complete corresponding source of its plugins (GPL-3.0).

  fm1-vita/                 FM-1 Vita at the commit these were built from (./build.sh plugins, docs/building.md)
  firmwares/<name>/tree/    each Felucca-family firmware as compiled, with FM-1 Vita's knob hooks (FE_PATCH.txt)
  firmwares/<name>/         beside tree/: the files its own generators made (fonts, tables, samples)
  firmwares/lunar-modulator the Lunar Modulator source, built with FM1_GPL_MODS=1

The upstream repositories and commits: fm1-vita/firmwares.lock.
TXT
( cd $S && zip -qr -9 "../../fm1vita-plugins-src-$VER.zip" . )

rm -rf dist/stage
( cd dist && sha256sum * > SHA256SUMS )
ls -l dist
