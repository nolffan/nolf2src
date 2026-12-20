#!/usr/bin/env python3
"""The install scripts and the retail checksum list of a game directory's
public archive.

NOLF2's own copy of ext/tools/mkinstall.py, which read the disc images and
the installed retail game. This one reads neither: only the lists in
build/.

  build/mkinstall.py <gamedir> <outdir> [--write-doc]

A game directory holds the retail game's data as well as what we built: the
.rez archives of the discs (with the retail game DLLs inside them zeroed),
the movies, and, as third-party runtime, RAD's binkw32.dll (legacy builds
only) and the Microsoft C++ and MFC DLLs (MANIFEST.txt's `data` and
`THIRD-PARTY` rows: build/retailextract.py). The public archive
(build/package.sh) leaves all of that out. The player puts it back with one
install script for each platform:

  linux-install.sh       bash, coreutils and python3 (its zlib inflates)
  windows-install.bat    cmd running the PowerShell it carries (5.1, as every
                         Windows 10 and 11 has; .NET's DeflateStream inflates)
  mac-install.command    the Perl every Mac has, with its own modules (its
                         Compress::Raw::Zlib inflates), for CrossOver or
                         another Wine

The 1.3 update's data ships with the release (assets/), so the scripts ask
only for the discs. Each script has three modes:

  (no option)  The full install from the player's images of the two discs
               of No One Lives Forever 2 (the European or the USA release),
               as .iso images or as raw .bin/.cue images (or a .zip of
               one), which the scripts convert to the .iso first. It first
               checks that the directory is the release unpacked and
               nothing else (SHA256SUMS). Then it copies each retail file
               out of the images as it is, then does --prepare, then
               --verify.
  --prepare    Prepares the retail files that are in the game directory:
               it writes zeros over the data of the retail game DLLs inside
               the .rez archives (P lines: the entries, by name; the script
               reads each archive's own directory, thus it works on an
               archive of any edition), and it makes the live settings
               from the shipped ones if they are not there (O lines). A
               prepared file stays as it is.
  --verify     Checks each retail file against RETAIL.sha256. It needs no
               disc image.

None of them reads ISO 9660 or an InstallShield header. An image is
recognised by its size and SHA-256 (those of the .iso: a .bin is converted,
then checked), and then every byte the game needs is known. This script
writes it as a list:

  NOLF2INSTALL 3
  D <id> <size> <SHA-256> <name>      a disc's .iso
  R <id> <size>                       its raw .bin's size (2352-byte sectors)
  S <name> <id>...                    a set of discs the game installs from:
                                      Europe, USA, USA with the other dump
                                      of its disc 2 (redump's "(Alt)")
  V <n> <size> <SHA-256> <path>       a retail file ...
  W copy|is <id>:<offset>:<length>... ... and a way to read it: those byte
                                      ranges, joined, are the file (copy),
                                      or the InstallShield 6 cabinet data
                                      it is stored as (is: a run of chunks,
                                      each a 16-bit length and a raw
                                      deflate stream of up to 32 KB). A
                                      file split across cabinets has one
                                      range in each. One W per set it
                                      differs in; the script takes the
                                      first whose images it has.
  F <path> <size> <SHA-256> - <n>     a file of the game directory, copied
                                      from retail file <n>, by:
  C <length>                          its bytes, as they are
  E                                   its end: the script checks its size
                                      and SHA-256 before it moves it into
                                      place
  P <path> <size> <SHA-256> <entry>...  an archive --prepare zeroes: its
                                      prepared size and SHA-256, and the
                                      entries it zeroes
  O <path> <path>                     the live settings, and the file
                                      --prepare copies to them

The settings: autoexec.cfg and Profiles/Default.prf are the 1.3 update's
shipped settings and default profile. The game rewrites both. The archive
carries them as autoexec.cfg.retail and Default.prf.retail (assets/game/),
so that a release unpacked over an installed game keeps the player's, and
--prepare makes the live files from them only if there are none.

The list comes from two lists in build/: build/retail-files.txt (each retail
file's size and SHA-256, and where its bytes are on the European and the
USA discs) and build/retail-ranges.txt (the zeroed DLLs in each archive,
and the archive's SHA-256 after that). The fixed ranges of
retail-ranges.txt are only a check here. A game directory built with the
retail game is checked against them: the zeroed entries that each
archive's own directory gives must be at those ranges, and the retail
archive (out/retail/, or NOLF2SRC_RETAIL, which build/variant.sh sets),
zeroed by its directory, must give the SHA-256 of the list. Each file the
scripts write must be in the game directory as --prepare leaves it. One
built without the retail game (NODISCS=1: it has the file NOT-PLAYABLE.txt)
has no game data to check, and gives the same scripts.

The list goes at the end of each script, after a marker line (in the Perl
one, after its __END__); the scripts' code is
build/game-scripts/linux-install.sh, windows-install.ps1 (the .bat's
header is BAT_HEADER below) and mac-install.command.

Writes <outdir>/linux-install.sh, <outdir>/windows-install.bat,
<outdir>/mac-install.command; <outdir>/disc-files.txt, the game
directory's paths the scripts write (the archive leaves them out); and
<outdir>/RETAIL.sha256, the prepared retail files in `sha256sum` format
(not the live settings, which the game rewrites).

The table of retail files in docs/INSTALL.md ("Manual install") comes from
the same data. This script compares it with the blocks between the
`<!-- retail-files <name> -->` and `<!-- end retail-files <name> -->`
lines, and stops if they are not the same. --write-doc writes them. The
block game is the game's data (the `data` rows), runtime is the Microsoft
runtime (the `THIRD-PARTY` rows of both builds), and legacy is the retail
middleware that only the legacy build has (the `THIRD-PARTY` rows of
build/retailextract.py's OPEN_RUNTIME, which the modern build replaces).
"""
import hashlib
import os
import re
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "build"))
import discs as disclist  # noqa: E402
import retailextract as rx  # noqa: E402

SCRIPTS = os.path.join(REPO, "build", "game-scripts")
DOC = os.path.join(REPO, "docs", "INSTALL.md")
# the retail game, as build/discs.py installs it (build/variant.sh sets
# NOLF2SRC_RETAIL: its tree has no out/retail/)
RETAILDIR = os.environ.get("NOLF2SRC_RETAIL") or os.path.join(REPO, "out", "retail", rx.RETAIL_RELEASE)
TAG = "NOLF2"
MARKER = f"__{TAG}_INSTALL_DATA__"
CHUNK = 1 << 20
SECTOR = 2048
RAW_SECTOR = 2352
NODISCS_MARK = "NOT-PLAYABLE.txt"   # build/all.sh, NOLF2SRC_NODISCS=1
# The settings the game rewrites: their shipped copies in the game
# directory (from assets/game/), and the live file each starts.
SETTINGS = {"autoexec.cfg.retail": "autoexec.cfg",
            "Default.prf.retail": "Profiles/Default.prf"}


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(CHUNK), b""):
            h.update(b)
    return h.hexdigest()


def rez_entries(f):
    """{lower-case name: (name, offset, size)} of each resource of a REZ
    archive (an open binary file), from its own directory. The name is the
    path in the archive, then a dot and the extension that the resource's
    type gives (its four bytes, reversed: "LLD" is .dll). A directory of
    size 0 is empty (GAME.REZ has some, several at one position). The
    algorithm of the install scripts' --prepare."""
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
            if size == 0:              # an empty directory (GAME.REZ has some)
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


def prepared(path, names):
    """(the zeroed entries [(offset, size, name)], the prepared size and
    SHA-256) of an archive: zeros over the data of the named entries."""
    with open(path, "rb") as f:
        try:
            ents = rez_entries(f)
        except ValueError as e:
            sys.exit(f"mkinstall: {path}: {e}")
        f.seek(0)
        data = bytearray(f.read())
    hits = []
    for n in names:
        if n.lower() not in ents:
            sys.exit(f"mkinstall: {path} has no entry {n}")
        full, pos, size = ents[n.lower()]
        hits.append((pos, size, full))
        data[pos:pos + size] = bytes(size)
    return sorted(hits), len(data), hashlib.sha256(data).hexdigest()


def doc_table(rows):
    """A Markdown table of (retail path, game path, note) rows."""
    out = ["| Retail file (in the installed game) | Copy it to | Note |",
           "|---|---|---|"]
    for rp, rel, note in rows:
        out.append(f"| `{rp}` | `{rel}` | {note} |")
    return "\n".join(out) + "\n"


def doc_blocks(text):
    """{name: (start, end)} of the generated blocks of INSTALL.md (their
    contents: between the two marker lines)."""
    out = {}
    for m in re.finditer(r"^<!-- retail-files (\S+) -->\n", text, re.M):
        e = text.find(f"<!-- end retail-files {m.group(1)} -->", m.end())
        if e < 0:
            sys.exit(f"mkinstall: {DOC}: no end of the block {m.group(1)}")
        out[m.group(1)] = (m.end(), e)
    return out


def check_doc(blocks, write):
    text = open(DOC, encoding="utf-8").read()
    have = doc_blocks(text)
    stale = [n for n in blocks if n not in have or text[have[n][0]:have[n][1]] != blocks[n]]
    if not stale:
        return
    if not write:
        sys.exit(f"mkinstall: the table of retail files in docs/INSTALL.md is not what the "
                 f"install data gives (blocks {', '.join(stale)}): run "
                 "build/mkinstall.py <gamedir> <outdir> --write-doc")
    for n in sorted(stale, key=lambda n: -have[n][0] if n in have else 0):
        if n not in have:
            sys.exit(f"mkinstall: {DOC} has no block {n} (<!-- retail-files {n} -->)")
        s, e = have[n]
        text = text[:s] + blocks[n] + text[e:]
    with open(DOC, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"   install scripts: wrote the blocks {', '.join(stale)} of docs/INSTALL.md")


def main():
    args = [a for a in sys.argv[1:] if a != "--write-doc"]
    if len(args) != 2:
        sys.exit(__doc__)
    write_doc = "--write-doc" in sys.argv[1:]
    game, outdir = args[0].rstrip("/"), args[1]
    nodiscs = os.path.isfile(os.path.join(game, NODISCS_MARK))
    lst = disclist.load("retail")
    ranges = rx.load_ranges()
    retail = {f.path.lower(): f for f in lst.files}
    open_runtime = {name.lower() for name, _ in rx.OPEN_RUNTIME}

    # What in the game directory came from the discs, and from which file
    # (build/all.sh's MANIFEST.txt); the modern build has EXT rows (its own
    # Bink player, in place of the retail middleware).
    wanted, origin, modern = {}, {}, False
    for line in open(os.path.join(game, "MANIFEST.txt")):
        line = line.rstrip("\n")
        if line.startswith("#") or "\t" not in line:
            continue
        frm, rel = line.split("\t", 1)
        modern = modern or frm.startswith("EXT ")
        m = re.match(r"(data|THIRD-PARTY) ([^:]+):(.+?)( \(.*\))?$", frm)
        if not m:
            continue
        if m.group(2) != rx.RETAIL_RELEASE:
            sys.exit(f"mkinstall: {rel} came from {m.group(2)}, not {rx.RETAIL_RELEASE}")
        f = retail.get(m.group(3).lower())
        if f is None:
            sys.exit(f"mkinstall: {rel}: {m.group(3)} is not in build/retail-files.txt")
        wanted[rel] = f
        origin[rel] = m.group(1)
    for rel in list(wanted) + [f.path for f in wanted.values()] + list(SETTINGS.values()):
        if re.search(r"[\s\"'`$\\%!|]", rel):
            sys.exit(f"mkinstall: {rel}: a name the scripts do not quote")

    # Each retail file, and the ways to read it from the discs (not the
    # update's: what the game directory takes from it ships in assets/).
    disc_ids = set(lst.discs)
    sources, vlines, used = {}, [], set()
    for f in sorted({id(f): f for f in wanted.values()}.values(), key=lambda f: f.path.lower()):
        ways = [(k, r) for k, r in f.ways if all(i in disc_ids for i, _o, _n in r)]
        if not ways:
            sys.exit(f"mkinstall: {f.path}: on none of the discs (build/retail-files.txt)")
        n = len(sources) + 1
        sources[f.path] = n
        vlines.append(f"V {n} {f.size} {f.sha} {f.path}")
        for kind, r in ways:
            vlines.append(f"W {kind} " + " ".join(f"{i}:{o}:{c}" for i, o, c in r))
            used.update(i for i, _o, _c in r)

    records, preps, sums, written = [], [], [], []
    rows = {"game": [], "runtime": [], "legacy": []}
    crosschecked = readable = 0
    for rel in sorted(wanted, key=str.lower):
        f = wanted[rel]
        path = os.path.join(game, rel)
        zero = sorted(ranges.zero.get(f.path, []))
        note = ""
        if zero:
            # an archive that --prepare zeroes: its entries, by name
            psize, psha = ranges.zsum[f.path]
            if psize != f.size:
                sys.exit(f"mkinstall: {f.path}: build/retail-ranges.txt and retail-files.txt "
                         "do not agree on its size")
            names = [e for _o, _n, e in zero]
            preps.append(f"P {rel} {psize} {psha} {' '.join(names)}")
            note = "`--prepare` zeroes " + ", ".join(f"`{e}`" for e in names)
            # the cross-check of the fixed ranges: the archive's own
            # directory gives the same entries, at the same places; and
            # the retail archive, zeroed by it, gives the same file
            if not nodiscs:
                hits, _s, _h = prepared(path, names)
                if [(o, n, e.lower()) for o, n, e in hits] != \
                   [(o, n, e.lower()) for o, n, e in zero]:
                    sys.exit(f"mkinstall: {rel}: its directory gives other entries than "
                             "build/retail-ranges.txt")
                crosschecked += 1
            raw = os.path.join(RETAILDIR, f.path)
            if os.path.isfile(raw) and os.path.getsize(raw) == f.size:
                _hits, s, h = prepared(raw, names)
                if (s, h) != (psize, psha):
                    sys.exit(f"mkinstall: {raw}, zeroed by its directory, is not the "
                             "file build/retail-ranges.txt gives")
                crosschecked += 1
        else:
            psize, psha = f.size, f.sha
            # each archive's directory must be one that --prepare reads
            # (GAME.REZ has empty directories)
            if not nodiscs and rel.lower().endswith(".rez"):
                with open(path, "rb") as fh:
                    try:
                        rez_entries(fh)
                    except ValueError as e:
                        sys.exit(f"mkinstall: {rel}: --prepare cannot read its directory: {e}")
                readable += 1
            if f.path in ranges.zsum and ranges.zsum[f.path] != (psize, psha):
                sys.exit(f"mkinstall: {f.path}: build/retail-ranges.txt gives it another "
                         "SHA-256, but no entry to zero")
        if not nodiscs and (not os.path.isfile(path) or os.path.getsize(path) != psize
                            or sha256(path) != psha):
            sys.exit(f"mkinstall: {rel} in {game} is not what the scripts would write "
                     "(build/retail-files.txt, build/retail-ranges.txt)")
        records.append(f"F {rel} {f.size} {f.sha} - {sources[f.path]}")
        records.append(f"C {f.size}")
        records.append("E")
        written.append(rel)
        sums.append(f"{psha}  {rel}")
        if origin[rel] == "data":
            block = "game"
        elif os.path.basename(rel).lower() in open_runtime:
            block = "legacy"
            if modern:
                sys.exit(f"mkinstall: the modern build has the retail {rel} (a THIRD-PARTY row)")
        else:
            block = "runtime"
        rows[block].append((f.path, rel, note))
    # the shipped settings, ours (assets/game/): --prepare makes the live
    # files from them, if there are none
    olines = []
    for copy, live in SETTINGS.items():
        if not os.path.isfile(os.path.join(game, copy)):
            sys.exit(f"mkinstall: {game} has no {copy}")
        olines.append(f"O {live} {copy}")
        written.append(live)
    blocks = {"game": doc_table(rows["game"]), "runtime": doc_table(rows["runtime"])}
    if not modern:
        blocks["legacy"] = doc_table(rows["legacy"])
    check_doc(blocks, write_doc)

    data = [f"{TAG}INSTALL 3"]
    for i, d in lst.discs.items():
        if i in used:
            data.append(f"D {i} {d.size} {d.sha} {d.name}")
            # its raw .bin: one 2352-byte sector for each 2048 bytes of the .iso
            data.append(f"R {i} {d.size // SECTOR * RAW_SECTOR}")
    for name, ids in lst.sets:
        if all(i in used for i in ids):
            data.append(f"S {name} {' '.join(ids)}")
    data += vlines + records + preps + olines

    os.makedirs(outdir, exist_ok=True)
    body = open(os.path.join(SCRIPTS, "linux-install.sh")).read()
    with open(os.path.join(outdir, "linux-install.sh"), "w", newline="\n") as fh:
        fh.write(body + MARKER + "\n" + "\n".join(data) + "\n")
    os.chmod(os.path.join(outdir, "linux-install.sh"), 0o755)

    perl = open(os.path.join(SCRIPTS, "mac-install.command")).read()
    if not perl.endswith("\n__END__\n"):
        sys.exit("mkinstall: mac-install.command must end with __END__ (the list follows it)")
    with open(os.path.join(outdir, "mac-install.command"), "w", newline="\n") as fh:
        fh.write(perl + MARKER + "\n" + "\n".join(data) + "\n")
    os.chmod(os.path.join(outdir, "mac-install.command"), 0o755)

    ps = open(os.path.join(SCRIPTS, "windows-install.ps1")).read()
    psm = f"#__{TAG}_PS__"
    if not ps.isascii() or psm in ps or MARKER in ps:
        sys.exit("mkinstall: windows-install.ps1 must be ASCII, without the markers")
    bat = BAT_HEADER + [psm] + ps.splitlines() + [psm, MARKER] + data
    with open(os.path.join(outdir, "windows-install.bat"), "w", newline="\r\n") as fh:
        fh.write("\n".join(bat) + "\n")

    with open(os.path.join(outdir, "disc-files.txt"), "w") as fh:
        for rel in sorted(written, key=str.lower):
            fh.write(rel + "\n")
    with open(os.path.join(outdir, "RETAIL.sha256"), "w", newline="\n") as fh:
        fh.write("".join(line + "\n" for line in sorted(sums, key=lambda l: l[66:].lower())))
    print(f"   install scripts: {len(wanted)} files from {len(sources)} retail files on the "
          f"discs ({', '.join(n for n, ids in lst.sets if all(i in used for i in ids))}); "
          f"RETAIL.sha256: {len(sums)} files"
          + (f"; {crosschecked} archives zeroed by their directories match "
             "build/retail-ranges.txt" if crosschecked else "")
          + (f"; {readable} more archives' directories read" if readable else ""))


# cmd runs this; everything from the first #__NOLF2_PS__ line on is never
# parsed by it (`exit /b` comes first). The PowerShell between the markers is
# written to a temporary .ps1 and run with -File, which passes the dropped or
# typed paths through as they are. The mode (--prepare, --verify) goes to
# PowerShell in NOLF2SRC_MODE, not as an argument: -File reads an argument
# that starts with "-" as a parameter name.
BAT_HEADER = r"""@echo off
rem windows-install.bat -- install the game data from your NOLF2 discs.
rem
rem   Drop the images of both discs of No One Lives Forever 2 (the European
rem   or the USA release) onto this file -- or put them in this folder or
rem   the one above it and double-click it. Then start the game with
rem   NOLF2.exe. (The 1.3 update's data comes with the release.) An image is
rem   a plain .iso, a raw .bin (or its .cue), or a .zip of one; a .bin or
rem   .zip is first converted to a temporary .iso in this folder (about
rem   0.6 GB a disc, removed at the end).
rem
rem   windows-install.bat --prepare   prepares the retail files that you
rem                                   copied here yourself: zeros over the
rem                                   retail game DLLs in the .rez archives
rem   windows-install.bat --verify    checks the retail files here against
rem                                   RETAIL.sha256
rem
rem First it checks that this folder is the release unpacked and nothing
rem else (SHA256SUMS: not copied over another installation or an older
rem release). It checks each image's SHA-256, copies the game's data out of
rem them into this folder and checks every file it writes. Then it does
rem what --prepare and --verify do. Nothing is installed or run from them.
rem In the legacy build it then registers the game as the original
rem installer did (the registry values the retail launcher reads: this
rem folder, the 1.3 update's data): for all users when run as an
rem administrator, else for this Windows user. The modern build's launcher
rem needs no registry.
setlocal
set "NOLF2SRC_SELF=%~f0"
set "NOLF2SRC_PS1=%TEMP%\nolf2-install-%RANDOM%%RANDOM%.ps1"
set "NOLF2SRC_MODE=install"
if /i "%~1"=="--prepare" set "NOLF2SRC_MODE=prepare"
if /i "%~1"=="--verify" set "NOLF2SRC_MODE=verify"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText($env:NOLF2SRC_SELF); $m='#'+'__NOLF2_PS__'; $a=$t.IndexOf($m); $b=$t.IndexOf($m,$a+1); [IO.File]::WriteAllText($env:NOLF2SRC_PS1,$t.Substring($a,$b-$a))"
if errorlevel 1 goto failed
if not "%NOLF2SRC_MODE%"=="install" goto mode
powershell -NoProfile -ExecutionPolicy Bypass -File "%NOLF2SRC_PS1%" "%~f0" %*
goto ran
:mode
powershell -NoProfile -ExecutionPolicy Bypass -File "%NOLF2SRC_PS1%" "%~f0"
:ran
set "NOLF2SRC_RC=%errorlevel%"
del "%NOLF2SRC_PS1%" 2>nul
pause
exit /b %NOLF2SRC_RC%
:failed
echo Could not start PowerShell.
pause
exit /b 1""".splitlines()

if __name__ == "__main__":
    main()
