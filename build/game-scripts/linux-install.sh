#!/usr/bin/env bash
# linux-install.sh -- install the game data from your NOLF2 discs.
#
#   ./linux-install.sh <disc image> <disc image>
#   ./linux-install.sh                 (finds them in this directory or the
#                                       one above it)
#   ./linux-install.sh --prepare       (prepares the retail files that you
#                                       copied here yourself)
#   ./linux-install.sh --verify        (checks the retail files here)
#
# The images are the two discs of No One Lives Forever 2 -- the European or
# the USA release -- in either order, each as any of
#
#   .iso   a plain image (2048-byte sectors), e.g. your own rip
#   .bin   a raw image (2352-byte sectors, e.g. redump's), or its .cue
#   .zip   a .zip that holds one such .bin (and its .cue)
#
# (The data of Sierra's free English 1.3 update comes with the release:
# nolf2src.rez and the shipped settings, assets/README.md.) First the
# script checks that this directory is the release unpacked, and nothing
# else: every file SHA256SUMS lists is here and unchanged, and no file is
# here that the release does not have, nor one the game writes as it runs
# (check_dir; it refuses a release copied over another installation). A
# .bin, .cue or .zip is then converted to a temporary .iso in this
# directory (about 0.6 GB a disc, removed at the end). The script checks
# each image's SHA-256, then copies the game's data out of them into this
# directory -- the .rez archives, the movies, and Bink and the Microsoft
# runtime where this build uses them -- and checks every file it writes.
# Then it does what --prepare and --verify do. Nothing is installed or run
# from the discs, and nothing else is changed. It can be run again: a file
# already in place is checked and kept, and saves, profiles, settings, logs
# and screenshots are left alone. Then play with ./linux-run.sh.
#
# --prepare: in the retail .rez archives here, write zeros over the retail
# game DLLs (the game DLLs here are built from source). It reads the
# directory of each archive and finds the DLLs by name, thus it works on
# the archives of any edition. It also makes the settings (autoexec.cfg,
# Profiles/Default.prf) from the shipped ones (autoexec.cfg.retail,
# Default.prf.retail), if they are not there. A prepared file stays as it
# is. Use it after you copy the retail files from an installed game
# (docs/INSTALL.md, "Manual install").
#
# --verify: check each retail file here against RETAIL.sha256, and show
# each file as OK, MISSING or DIFFERENT. The exit status is 0 only if each
# file is OK. It needs no disc image.
#
# NOLF2's setup stores its files compressed, in InstallShield cabinets that
# span both discs: python3 (its zlib) unpacks them, with bash, sha256sum,
# stat and sed (GNU coreutils; a Steam Deck has them all). --prepare needs
# python3, --verify sha256sum. The list of files, at the end of this
# script, says for each one which bytes of which image it is made of
# (build/mkinstall.py).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SELF="$HERE/$(basename "${BASH_SOURCE[0]}")"
ME=linux-install.sh

MODE=install
case "${1:-}" in
--prepare) MODE=prepare; shift ;;
--verify)  MODE=verify; shift ;;
-h|--help) sed -n '2,9p' "$SELF" | sed 's/^# \{0,1\}//'; exit 0 ;;
-*)        echo "$ME: $1: not an option (--prepare, --verify, or the disc images)" >&2; exit 2 ;;
esac
if [ "$MODE" != install ] && [ $# -gt 0 ]; then
    echo "$ME: --$MODE takes no arguments" >&2
    exit 2
fi
case $MODE in
install) TOOLS="python3 sha256sum stat sed" ;;
prepare) TOOLS="python3" ;;
verify)  TOOLS="sha256sum" ;;
esac
for t in $TOOLS; do
    command -v "$t" >/dev/null || { echo "$ME: needs $t" >&2; exit 1; }
done

data() { sed -n '/^__NOLF2_INSTALL_DATA__$/,$p' "$SELF" | tail -n +2; }

# prepare: --prepare (the list's P and O lines). python3 reads the
# directory of each archive: a REZ archive (RezMgr, version 1) has a header
# (127 bytes of text, then the version, the position and the size of its
# root directory), and each directory is a list of entries: a directory
# (type 1, its position, size and time, its name) or a resource (type 0,
# its position, size, time, ID, type, number of keys, its name, its
# comment, its keys). The extension of a resource's name is its type,
# reversed ("LLD" is .dll). It writes zeros over the data of the named
# resources, in a copy that then replaces the archive (thus a link to
# another file stays as it is).
prepare() {
    python3 - "$SELF" "$HERE" <<'PY'
import os, shutil, struct, sys
self_path, here = sys.argv[1], sys.argv[2]
text = open(self_path, "rb").read().decode("latin-1")
marker = "\n__NOLF2_INSTALL_DATA__\n"
lines = text[text.index(marker) + len(marker):].splitlines()
CHUNK = 1 << 20

def entries(f):
    """{lower-case name: (name, offset, size)} of each resource."""
    f.seek(0, 2)
    end = f.tell()
    f.seek(0)
    head = f.read(139)
    if len(head) < 139 or b"RezMgr" not in head[:127]:
        raise ValueError("not a REZ archive")
    version, root, rsize = struct.unpack_from("<3I", head, 127)
    if version != 1:
        raise ValueError(f"REZ version {version}, not 1")
    out, todo, seen = {}, [(root, rsize, "")], set()
    def cstr(data, off):
        z = data.index(b"\0", off)
        return data[off:z].decode("latin-1"), z + 1
    try:
        while todo:
            pos, size, prefix = todo.pop()
            if size == 0:          # an empty directory (GAME.REZ has some)
                continue
            if pos + size > end or (pos, size) in seen:
                raise ValueError("a damaged directory")
            seen.add((pos, size))
            f.seek(pos)
            data = f.read(size)
            off = 0
            while off < size:
                kind, = struct.unpack_from("<I", data, off)
                if kind == 1:
                    dpos, dsize, _t = struct.unpack_from("<3I", data, off + 4)
                    name, off = cstr(data, off + 16)
                    todo.append((dpos, dsize, f"{prefix}{name}/"))
                elif kind == 0:
                    rpos, rlen, _t, _id, rtype, nkeys = struct.unpack_from("<6I", data, off + 4)
                    name, off = cstr(data, off + 28)
                    _desc, off = cstr(data, off)
                    off += 4 * nkeys
                    ext = struct.pack("<I", rtype).rstrip(b"\0")[::-1].decode("latin-1").lower()
                    full = f"{prefix}{name}" + (f".{ext}" if ext else "")
                    if rpos + rlen > end:
                        raise ValueError(f"{full} goes past the end")
                    out[full.lower()] = (full, rpos, rlen)
                else:
                    raise ValueError("a damaged directory")
    except (struct.error, ValueError, UnicodeDecodeError) as e:
        raise ValueError(f"a damaged directory ({e})")
    return out

def zeros(f, pos, n):
    f.seek(pos)
    while n:
        b = f.read(min(n, CHUNK))
        if b.count(0) != len(b):
            return False
        n -= len(b)
    return True

bad = 0
for l in lines:
    p = l.split(" ")
    if p[0] == "P":
        name, names = p[1], p[4:]
        path = os.path.join(here, name)
        if not os.path.isfile(path):
            print(f"{name}: not here (skipped)")
            continue
        try:
            with open(path, "rb") as f:
                ents = entries(f)
                lack = [n for n in names if n.lower() not in ents]
                hits = [ents[n.lower()] for n in names if n.lower() in ents]
                todo = [h for h in hits if not zeros(f, h[1], h[2])]
        except (OSError, ValueError) as e:
            print(f"{name}: {e}", file=sys.stderr)
            bad += 1
            continue
        if lack:
            print(f"{name}: it has no {', '.join(lack)}: not an archive this script knows",
                  file=sys.stderr)
            bad += 1
            continue
        if not todo:
            print(f"{name}: prepared")
            continue
        part = path + ".part"
        shutil.copyfile(path, part)
        with open(part, "r+b") as f:
            for _n, pos, n in todo:
                f.seek(pos)
                while n:
                    k = min(n, CHUNK)
                    f.write(bytes(k))
                    n -= k
        os.replace(part, path)
        print(f"{name}: zeroed {', '.join(h[0] for h in todo)}")
    elif p[0] == "O":
        live, src = os.path.join(here, p[1]), os.path.join(here, p[2])
        if os.path.exists(live) or not os.path.isfile(src):
            continue
        os.makedirs(os.path.dirname(live), exist_ok=True)
        shutil.copyfile(src, live + ".part")
        os.replace(live + ".part", live)
        print(f"{p[1]}: made from {p[2]}")
os.makedirs(os.path.join(here, "Save"), exist_ok=True)
sys.exit(1 if bad else 0)
PY
}

# verify: --verify. RETAIL.sha256 lists the retail files, as --prepare
# leaves them.
verify() {
    local sum path got ok=0 miss=0 diff=0
    if [ ! -f "$HERE/RETAIL.sha256" ]; then
        echo "$ME: RETAIL.sha256 is not here" >&2
        return 1
    fi
    echo "RETAIL.sha256:"
    while read -r sum path; do
        path=${path%$'\r'}
        path=${path#\*}
        [ -n "$path" ] || continue
        if [ ! -f "$HERE/$path" ]; then
            echo "  MISSING    $path"
            miss=$((miss + 1))
            continue
        fi
        got=$(sha256sum < "$HERE/$path")
        if [ "${got%% *}" = "$sum" ]; then
            echo "  OK         $path"
            ok=$((ok + 1))
        else
            echo "  DIFFERENT  $path"
            diff=$((diff + 1))
        fi
    done < "$HERE/RETAIL.sha256"
    echo "verify: $ok OK, $miss MISSING, $diff DIFFERENT"
    if [ $((miss + diff)) -ne 0 ]; then
        echo "Some retail files are not correct. docs/INSTALL.md (\"Manual install\") tells what to do." >&2
        return 1
    fi
    echo "verify: all the retail files are correct."
}

case $MODE in
prepare) prepare; exit ;;
verify)  verify; exit ;;
esac

# This directory: the release unpacked, and nothing else? SHA256SUMS (the
# archive's last file) lists every file the archive holds. Each must be
# here as it was shipped, and nothing may be here that is neither that nor
# a file this script writes (the list's F lines), nor what the game writes
# as it runs (saves, profiles, settings, logs, screenshots, the launcher's
# command file, mods) nor a disc image or the update -- which is what
# copying the release over another installation, or over an older release,
# leaves.
check_dir() {
    local sums="$HERE/SHA256SUMS" sha rel tag n=0
    local -A SUM WRITE
    local -a bad=() extra=()
    [ -f "$sums" ] || {
        echo "$ME: SHA256SUMS is missing: run the script in the directory the release unpacked to" >&2
        exit 1; }
    while read -r sha rel; do SUM[$rel]=$sha; done < "$sums"
    while read -r tag rel _; do [ "$tag" = F ] && WRITE[$rel]=1; done < <(data)
    echo "checking this directory ..."
    for rel in "${!SUM[@]}"; do
        [ -n "${WRITE[$rel]:-}" ] && continue           # the script writes it
        if [ ! -f "$HERE/$rel" ]; then bad+=("missing: $rel")
        elif [ "$(sha256sum < "$HERE/$rel" | cut -d' ' -f1)" != "${SUM[$rel]}" ]; then
            bad+=("changed: $rel")
        fi
    done
    while IFS= read -r -d '' rel; do
        rel=${rel#./}
        { [ -n "${SUM[$rel]:-}" ] || [ -n "${WRITE[$rel]:-}" ]; } && continue
        shopt -s nocasematch
        case "$rel" in
        SHA256SUMS|autoexec.cfg|display.cfg|s_autoexec.cfg|launchcmds.txt|run-cmds.txt|BanList.txt) ;;
        nolf2-update_1x3.exe) ;;
        Save/*|Profiles/*|custom/Mods/*|custom/Resources/*) ;;
        *.part|*/Thumbs.db|Thumbs.db|*/desktop.ini|desktop.ini|*/.DS_Store|.DS_Store) ;;
        */*) extra+=("$rel") ;;
        *.log|*.bmp|*.tga|*.iso|*.bin|*.cue|*.zip) ;;    # top level only
        *) extra+=("$rel") ;;
        esac
        shopt -u nocasematch
    done < <(cd "$HERE" && find . \( -type f -o -type l \) -print0)
    [ ${#bad[@]} -eq 0 ] && [ ${#extra[@]} -eq 0 ] && return 0
    {
        echo
        echo "$ME: this directory is not just this release, unpacked:"
        for rel in "${bad[@]}"; do echo "  $rel"; done
        for rel in "${extra[@]}"; do
            n=$((n + 1))
            [ $n -le 20 ] && echo "  not part of it: $rel"
        done
        [ $n -le 20 ] || echo "  ... and $((n - 20)) more files not part of it"
        echo
        echo "The release is the whole game, not a patch: do not copy it over another"
        echo "installation, or over an older release. Unpack it into a new, empty"
        echo "directory and run linux-install.sh there. (Your saved games and profiles"
        echo "are in the old directory's Save/ and Profiles/: copy those folders across"
        echo "afterwards.)"
    } >&2
    exit 1
}
check_dir

# The images: their sizes and checksums, and the sets the game installs
# from, from the list.
declare -A SIZE SHA NAME RAW HAVE
SETS=()
while read -r tag id size sha name; do
    case "$tag" in
    D)   SIZE[$id]=$size; SHA[$id]=$sha; NAME[$id]=$name ;;
    R)   RAW[$id]=$size ;;
    S)   SETS+=("$id $size $sha $name") ;;   # name, then its images
    esac
done < <(data)

# complete: is there a set every image of which is found?
complete() {
    local s i ok
    for s in "${SETS[@]}"; do
        ok=1
        for i in ${s#* }; do [ -n "${HAVE[$i]:-}" ] || ok=0; done
        [ $ok = 0 ] || return 0
    done
    return 1
}

# Converted images, removed however the script ends.
TEMPS=()
cleanup() { [ ${#TEMPS[@]} -eq 0 ] || rm -f "${TEMPS[@]}"; }
trap cleanup EXIT

# raw <cmd> <file> [out]: a redump image's raw (2352-byte sector) data.
#   raw size <.bin|.zip>          its size (a .zip's one .bin)
#   raw iso  <.bin|.zip> <out>    the 2048 bytes of user data of each sector
#                                 (after the 16-byte sync and header, and
#                                 on a MODE2 track its 8-byte subheader)
raw() {
    python3 - "$@" <<'PY'
import sys, zipfile
cmd, src = sys.argv[1], sys.argv[2]
try:
    z = zipfile.ZipFile(src) if zipfile.is_zipfile(src) else None
except (zipfile.BadZipFile, OSError):    # not a disc: matches no size
    z = None
    if src.lower().endswith(".zip"):
        print(0)
        sys.exit(0)
if z:
    bins = [i for i in z.infolist() if i.filename.lower().endswith(".bin")]
    if len(bins) != 1:                    # not a disc: matches no size
        print(0)
        sys.exit(0)
    size, f = bins[0].file_size, (z.open(bins[0]) if cmd == "iso" else None)
else:
    import os
    size, f = os.path.getsize(src), (open(src, "rb") if cmd == "iso" else None)
if cmd == "size":
    print(size)
    sys.exit(0)
S, B, k = 2352, 512, None
with open(sys.argv[3], "wb") as out:
    while True:
        buf = f.read(S * B)
        if not buf:
            break
        while len(buf) % S:               # a zip stream can read short
            more = f.read(S - len(buf) % S)
            if not more:
                sys.exit(f"linux-install.sh: {src}: not whole 2352-byte sectors")
            buf += more
        # the user data: after the 16-byte sync and header (MODE1, the
        # European discs), and the 8-byte subheader of MODE2 (the USA ones),
        # the track's mode as its first sector's header gives it
        if k is None:
            k = 24 if buf[15] == 2 else 16
        out.write(b"".join(buf[i + k:i + k + 2048] for i in range(0, len(buf), S)))
PY
}

# take <file> <label>: which image a file is, if any (by size, then SHA-256)
take() {
    local f=$1 label=$2 size id sum=
    size=$(stat -L -c %s "$f")
    for id in "${!SIZE[@]}"; do
        [ -z "${HAVE[$id]:-}" ] && [ "$size" = "${SIZE[$id]}" ] || continue
        if [ -z "$sum" ]; then
            echo "checking $label ..."
            sum=$(sha256sum < "$f" | cut -d' ' -f1)
        fi
        if [ "$sum" = "${SHA[$id]}" ]; then
            HAVE[$id]=$f
            echo "  ${NAME[$id]}"
            return 0
        fi
    done
    [ -z "$sum" ] || echo "  the size of an image, but not its contents (a bad copy?)"
    return 1
}

CANDIDATES=("$@")
if [ ${#CANDIDATES[@]} -eq 0 ]; then
    # .iso first: one is used as it is, the others need converting.
    shopt -s nullglob nocaseglob
    CANDIDATES=("$HERE"/*.iso "$HERE"/../*.iso
                "$HERE"/*.bin "$HERE"/../*.bin "$HERE"/*.zip "$HERE"/../*.zip)
    shopt -u nullglob nocaseglob
fi
for f in "${CANDIDATES[@]}"; do
    complete && break
    [ -f "$f" ] || { echo "$ME: $f: no such file" >&2; exit 1; }
    label=$(basename "$f")
    case "${f,,}" in
    *.cue)
        bin=$(sed -n 's/^[[:space:]]*FILE[[:space:]]*"\(.*\)"[[:space:]].*/\1/p' "$f" | head -1)
        grep -qi 'TRACK[[:space:]]*01[[:space:]]*MODE[12]/2352' "$f" && [ -n "$bin" ] || {
            echo "  $label: not a one-track MODE1/2352 or MODE2/2352 cue sheet; skipped"; continue; }
        f="$(dirname "$f")/$bin"
        [ -f "$f" ] || { echo "$ME: $label names $bin, which is not beside it" >&2; exit 1; }
        ;& # on as the .bin
    *.bin|*.zip)
        size=$(raw size "$f")
        for id in "${!RAW[@]}"; do
            [ -z "${HAVE[$id]:-}" ] && [ "$size" = "${RAW[$id]}" ] || continue
            tmp="$HERE/.disc-${#TEMPS[@]}.iso.part"
            TEMPS+=("$tmp")
            echo "converting $label to an .iso ..."
            raw iso "$f" "$tmp"
            take "$tmp" "$label (converted)" || rm -f "$tmp"
            break
        done ;;
    *)  take "$f" "$label" || true ;;
    esac
done
if ! complete; then
    echo "$ME: these are needed, and not all were found:" >&2
    for s in "${SETS[@]}"; do
        echo "  ${s%% *}:" >&2
        for id in ${s#* }; do
            if [ -n "${HAVE[$id]:-}" ]; then echo "    found:   ${NAME[$id]}" >&2
            else echo "    missing: ${NAME[$id]} (${SIZE[$id]} bytes, SHA-256 ${SHA[$id]})" >&2; fi
        done
    done
    echo "  (a disc as an .iso, or redump's .bin/.cue or .zip of it)" >&2
    exit 1
fi

# The files: python3 reads the list and the images, writes each file beside
# its place, checks it and moves it there. An archive that --prepare
# prepared already (P: its SHA-256 then) is in place too.
ARGS=()
for id in "${!HAVE[@]}"; do ARGS+=("$id=${HAVE[$id]}"); done
python3 - "$SELF" "$HERE" "${ARGS[@]}" <<'PY'
import hashlib, os, struct, sys, zlib
self_path, here = sys.argv[1], sys.argv[2]
have = dict(a.split("=", 1) for a in sys.argv[3:])
text = open(self_path, "rb").read().decode("latin-1")
marker = "\n__NOLF2_INSTALL_DATA__\n"
lines = text[text.index(marker) + len(marker):].splitlines()
CHUNK = 1 << 20

def fail(msg):
    sys.exit(f"linux-install.sh: {msg}")

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(CHUNK), b""):
            h.update(b)
    return h.hexdigest()

files = {}
def read_ranges(ranges):
    for ident, off, n in ranges:
        f = files.get(ident) or files.setdefault(ident, open(have[ident], "rb"))
        f.seek(off)
        while n:
            b = f.read(min(n, CHUNK))
            if not b:
                fail(f"{have[ident]} ended early")
            yield b
            n -= len(b)

def inflate(ranges):
    """InstallShield 6: chunks of a 16-bit length and a raw deflate stream."""
    buf, gen = b"", read_ranges(ranges)
    def need(n):
        nonlocal buf
        while len(buf) < n:
            more = next(gen, None)
            if more is None:
                return False
            buf += more
        return True
    while need(2):
        n, = struct.unpack_from("<H", buf)
        if not need(2 + n):
            fail("a compressed file ends early")
        yield zlib.decompress(buf[2:2 + n], -15)
        buf = buf[2 + n:]

class Reader:
    """A retail file's bytes, in order."""
    def __init__(self, kind, ranges):
        self.gen = read_ranges(ranges) if kind == "copy" else inflate(ranges)
        self.buf = b""
    def take(self, n):
        out = []
        while n:
            if not self.buf:
                self.buf = next(self.gen, b"")
                if not self.buf:
                    fail("a retail file ends early")
            b, self.buf = self.buf[:n], self.buf[n:]
            out.append(b)
            n -= len(b)
        return out

ways, vid = {}, None
for l in lines:
    p = l.split(" ")
    if p[0] == "V":
        vid = p[1]
    elif p[0] == "W" and vid not in ways:
        ranges = [(r.split(":")[0], int(r.split(":")[1]), int(r.split(":")[2])) for r in p[2:]]
        if all(i in have for i, _, _ in ranges):
            ways[vid] = (p[1], ranges)

def ok(path, size, sha):
    return os.path.isfile(path) and os.path.getsize(path) == size and sha256(path) == sha

prepared = {}
for l in lines:
    p = l.split(" ")
    if p[0] == "P":
        prepared[p[1]] = (int(p[2]), p[3])

written = kept = 0
skip, out = True, None
for l in lines:
    p = l.split(" ")
    tag = p[0]
    if tag == "F":
        name, size, sha, vid = p[1], int(p[2]), p[3], p[5]
        dest = os.path.join(here, name)
        skip = ok(dest, size, sha) or (name in prepared and ok(dest, *prepared[name]))
        if skip:
            kept += 1
            continue
        print(name, flush=True)
        if vid not in ways:
            fail(f"{name}: none of the images found has it")
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        part = dest + ".part"
        out, src = open(part, "wb"), Reader(*ways[vid])
    elif skip or tag not in ("C", "E"):
        continue
    elif tag == "C":
        for b in src.take(int(p[1])):
            out.write(b)
    elif tag == "E":
        out.close()
        if not ok(part, size, sha):
            os.remove(part)
            fail(f"{name} came out wrong (a disk error?); the files before it are in place")
        os.replace(part, dest)
        written += 1
print(f"copied: {written} files written, {kept} already in place.")
PY

# Then the same steps as the manual install: --prepare, then --verify.
cleanup                       # the converted images: not needed now
TEMPS=()
echo "preparing ..."
prepare
echo "verifying ..."
verify
echo "done. Play with ./linux-run.sh"
exit 0
