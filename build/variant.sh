#!/usr/bin/env bash
# The game built from the same source with project defines that the release
# build never has -- never for measuring: progress is only ever scored on the
# release build (`make`, `make progress`).
#
#   build/variant.sh debug         make debug          -> out/nolf2-legacy-debug/
#   build/variant.sh modern        make modern         -> out/nolf2-modern-release/
#   build/variant.sh modern-debug  make modern-debug   -> out/nolf2-modern-debug/
#
# (on the host the make targets run this in the build container; inside
# `make shell` run it directly). Play the result exactly like out/nolf2-legacy-release/:
# out/<name>/linux-run.sh, or ext/tools/playtest.sh out/<name> ...
#
#   debug    NOLF2SRC_DEBUG and symbols, for finding out why something goes
#            wrong. Compile + /Z7 /Oy- /D NOLF2SRC_DEBUG (debug information,
#            frame pointers kept so a backtrace can walk the stack; every
#            other flag, the optimisation included, is the release one);
#            resource scripts + /d NOLF2SRC_DEBUG;
#            link + /DEBUG /OPT:REF /INCREMENTAL:NO (a .pdb per binary, the
#            same unreferenced-code removal as release). The .pdb and .map of
#            every binary go beside it. src/nolf2src/nolf2src_debug.h's
#            NOLF2SRC_LOG lines go to nolf2src.log in the game's directory.
#   modern   NOLF2SRC_MODERN: the modern build's fixes and features
#            (docs/MODERN.md). Compile + /D NOLF2SRC_MODERN, resource scripts
#            + /d NOLF2SRC_MODERN. And open-source middleware in place of
#            RAD's (NOLF2SRC_MIDDLEWARE=open, build/ext.sh): our Bink player
#            on FFmpeg, built from src/modern/binkw32/ and the ext/ffmpeg
#            submodule into out/ext/ (shared by both modern variants); the
#            movies play.
##   modern-debug   both.
#
# The flags reach every compile and link through build/env.sh's
# NOLF2SRC_CFLAGS / NOLF2SRC_LDFLAGS, which are empty for every release
# command -- and which build/env.sh refuses outside the trees this script
# makes, so they cannot reach the release build by accident.
#
# It never touches the release build. The source is copied (without any
# build output) into out/build-<variant>/ and built there by the same
# build/all.sh, so src/*/Release -- what `make progress` scores -- and
# out/nolf2-legacy-release/ are left exactly as they were. The copy keeps its
# own build outputs from one run to the next, and only changed sources are
# rewritten into it, so a rebuild redoes only what changed. The game data
# are extracted into out/<name>/ on its first run (about 1.2 GB, a few
# minutes) and kept after that. Last, the game directory is packaged as
# out/<name>-private.tar.gz and -public.tar.gz, like the release build's
# (build/package.sh).
#
# NOLF2SRC_NODISCS=1 (make NODISCS=1 <variant>): without the retail game and
# the SDK, as build/all.sh says. The game directory is then
# out/<name>-nodiscs/, which does not play, and only
# out/<name>-public.tar.gz is made.
set -e
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO"

VARIANT="${1:-}"
case "$VARIANT" in
    debug)        CFLAGS="/Z7 /Oy- /D NOLF2SRC_DEBUG"
                  LDFLAGS="/DEBUG /OPT:REF /INCREMENTAL:NO"
                  RCFLAGS="/d NOLF2SRC_DEBUG" ;;
    modern)       CFLAGS="/D NOLF2SRC_MODERN"
                  LDFLAGS=""
                  RCFLAGS="/d NOLF2SRC_MODERN" ;;
    modern-debug) CFLAGS="/Z7 /Oy- /D NOLF2SRC_DEBUG /D NOLF2SRC_MODERN"
                  LDFLAGS="/DEBUG /OPT:REF /INCREMENTAL:NO"
                  RCFLAGS="/d NOLF2SRC_DEBUG /d NOLF2SRC_MODERN" ;;
    *) echo "usage: build/variant.sh debug|modern|modern-debug" >&2; exit 2 ;;
esac
# the game directory it builds: out/nolf2-<legacy|modern>-<release|debug>/
case "$VARIANT" in
    debug)        NAME=nolf2-legacy-debug ;;
    modern)       NAME=nolf2-modern-release ;;
    modern-debug) NAME=nolf2-modern-debug ;;
esac

if ! command -v wine >/dev/null 2>&1; then
    echo "error: no wine here -- run \`make $VARIANT\` from the repository root, or" >&2
    echo "       run this inside \`make shell\`." >&2
    exit 1
fi

TREE="$REPO/out/build-$VARIANT"
echo "== $VARIANT tree: src/ build/ ext/tools/ -> out/build-$VARIANT/ (sources only; its outputs kept)"
mkdir -p "$TREE"
python3 ext/tools/releasesrc.py mirror "$REPO/src" "$TREE/src"
# build/ and ext/tools/ copied; the compilers, lithrez's source (step 1b)
# and the modern build's FFmpeg (build/ext.sh, built once into out/ext/ for
# every variant) linked from ext/ (build/tree.sh)
source "$REPO/build/tree.sh"
nolf2src_tree_layout "$TREE" || exit 1
# the 1.3 update's data, which lithrez packs (step 1b)
[ -L "$TREE/assets" ] || ln -s ../../assets "$TREE/assets"
# docs/INSTALL.md, whose tables of retail files build/mkinstall.py checks
# (step package)
[ -L "$TREE/docs" ] || ln -s ../../docs "$TREE/docs"

export NOLF2SRC_CFLAGS="$CFLAGS"
export NOLF2SRC_LDFLAGS="$LDFLAGS"
export NOLF2SRC_RCFLAGS="$RCFLAGS"
GAMEDIR="out/$NAME"
[ "${NOLF2SRC_NODISCS:-0}" = 1 ] && GAMEDIR="out/$NAME-nodiscs"
export NOLF2SRC_GAME_OUT="$REPO/$GAMEDIR"
# the retail game and the SDK this checkout installed (build/retail.sh,
# build/jupiter.sh), not the tree's
source "$REPO/build/retail.sh"
source "$REPO/build/jupiter.sh"
export NOLF2SRC_RETAIL="$(retail_root)" NOLF2SRC_SDK="$(jupiter_root)"
export NOLF2SRC_PACKAGE=0
case "$VARIANT" in modern*) export NOLF2SRC_MIDDLEWARE=open NOLF2SRC_EXT_OUT="$REPO/out/ext" ;; esac
bash "$TREE/build/all.sh"

case "$VARIANT" in *debug)
    echo
    echo "== symbols: each built binary's .pdb (and .map) beside it in $GAMEDIR/"
    # MANIFEST.txt has `built <source>\t<installed path>` for every binary we
    # built; its .pdb is the link output's name with .pdb, and the debugger
    # looks for it by that name in the binary's own directory.
    grep '^built ' "$NOLF2SRC_GAME_OUT/MANIFEST.txt" | sort -u |
    while IFS=$'\t' read -r src dest; do
        src="${src#built }"
        pdb="$TREE/${src%.*}.pdb"
        if [ -f "$pdb" ]; then
            cp "$pdb" "$NOLF2SRC_GAME_OUT/$(dirname "$dest")/"
            echo "   $(dirname "$dest")/$(basename "$pdb")"
        else
            echo "   (no .pdb for $dest)"
        fi
        # the linker's map, for addresses no .pdb names (see nolf2src_crash.h)
        map="$TREE/${src%.*}.map"
        [ -f "$map" ] && cp "$map" "$NOLF2SRC_GAME_OUT/$(dirname "$dest")/"
    done ;;
esac
echo
if [ "${NOLF2SRC_NODISCS:-0}" = 1 ]; then
    echo "== package: $GAMEDIR/ -> out/$NAME-public.tar.gz (no private archive without the retail game)"
    bash "$TREE/build/package.sh" "$GAMEDIR" "$NAME"
    echo "== done: $GAMEDIR/ -- built without the retail game, it does not play (NOT-PLAYABLE.txt);"
    echo "   out/$NAME-public.tar.gz, installed from your disc images, does"
else
    echo "== package: out/$NAME/ -> out/$NAME-private.tar.gz, -public.tar.gz"
    bash "$TREE/build/package.sh" "out/$NAME"
    echo "== done: out/$NAME/ -- play it with out/$NAME/linux-run.sh"
fi
