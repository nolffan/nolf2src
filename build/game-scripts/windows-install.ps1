# windows-install.ps1 -- the PowerShell inside windows-install.bat
# (build/mkinstall.py puts it there; the .bat runs it with -File, passing its
# own path and the files dropped on it). Windows PowerShell 5.1; ASCII
# only, as it reads a .ps1 without a byte-order mark as the ANSI code page.
#
# What linux-install.sh does: check that the folder is the release unpacked
# and nothing else (SHA256SUMS), find the two disc images (the arguments,
# or the files in the game folder or the one above it; a redump .bin, .cue
# or .zip converted to a temporary .iso first), check their sizes and
# SHA-256, then write each file of the list at the end of the .bat from the
# retail file it names -- read from byte ranges of the images, as they are
# or as InstallShield 6 cabinet data (16-bit length, raw deflate stream;
# .NET's DeflateStream inflates them) -- by its records (C <length>: its
# bytes); check its size and SHA-256, and move it into place. Then it does
# what --prepare and --verify do (the .bat gives the mode in NOLF2SRC_MODE):
# --prepare writes zeros over the retail game DLLs inside the .rez archives
# (P <path> <size> <SHA-256> <entry>...: it finds the entries by name in the
# archive's own directory, thus it works on the archives of any edition)
# and makes the live settings from the shipped ones (O <live> <shipped>);
# a prepared file stays as it is. --verify checks each retail file against
# RETAIL.sha256, and shows it as OK, MISSING or DIFFERENT. Neither needs a
# disc image.
param(
    [Parameter(Mandatory = $true)][string]$Self,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Images
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $Self

# Converted images (.disc-<n>.iso.part), removed however the script ends.
$script:temps = @()
function Remove-Temps {
    foreach ($t in $script:temps) { Remove-Item -LiteralPath $t -Force -ErrorAction SilentlyContinue }
}

# Any other error: say it, and still remove the converted images.
trap {
    Write-Host ''
    Write-Host "windows-install: $_" -ForegroundColor Red
    if ($out) { $out.Close() }
    if ($streams) { foreach ($s in $streams.Values) { $s.Close() } }
    Remove-Temps
    exit 1
}

function Fail($msg) {
    Write-Host ''
    Write-Host "windows-install: $msg" -ForegroundColor Red
    Remove-Temps
    exit 1
}

function Get-Sha256($path) {
    return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
}

# The list: every line after the marker line.
$text = [IO.File]::ReadAllText($Self)
$marker = '__NOLF2_INSTALL' + '_DATA__'
$at = $text.IndexOf("`n" + $marker)
if ($at -lt 0) { Fail 'the file list is missing from the .bat' }
$lines = $text.Substring($at + 1 + $marker.Length) -split "`r?`n" | Where-Object { $_ -ne '' }

# The mode: the .bat sets NOLF2SRC_MODE from its first argument (--prepare,
# --verify), so that PowerShell does not read the option as a parameter.
$mode = $env:NOLF2SRC_MODE
if (-not $mode) { $mode = 'install' }
$latin = [Text.Encoding]::GetEncoding(28591)

# A REZ archive's resources, from its own directory: a hashtable of
# lower-case name -> @(name, offset, size), or a message. The header is 127
# bytes of text, then the version (1), and the position and the size of
# the root directory. A directory is a list of entries: a directory (type
# 1, its position, size and time, its name) or a resource (type 0, its
# position, size, time, ID, type, number of keys, its name, its comment,
# its keys). The extension of a resource's name is its type, reversed
# ("LLD" is .dll).
function Get-RezEntries($path) {
    $fs = [IO.File]::OpenRead($path)
    try {
        $end = [int64]$fs.Length
        $br = New-Object IO.BinaryReader($fs)
        if ($end -lt 139) { return 'not a REZ archive' }
        $head = $br.ReadBytes(139)
        if ($latin.GetString($head, 0, 127).IndexOf('RezMgr') -lt 0) { return 'not a REZ archive' }
        $version = [BitConverter]::ToUInt32($head, 127)
        if ($version -ne 1) { return "REZ version $version, not 1" }
        $out = @{}
        $seen = @{}
        $todo = New-Object Collections.ArrayList
        [void]$todo.Add(@([int64][BitConverter]::ToUInt32($head, 131), [int64][BitConverter]::ToUInt32($head, 135), ''))
        while ($todo.Count -gt 0) {
            $d = $todo[$todo.Count - 1]
            $todo.RemoveAt($todo.Count - 1)
            $pos = $d[0]
            $size = $d[1]
            $prefix = $d[2]
            if ($size -eq 0) { continue }      # an empty directory (GAME.REZ has some)
            if ($pos + $size -gt $end -or $seen.ContainsKey("$pos/$size")) { return 'a damaged directory' }
            $seen["$pos/$size"] = $true
            $fs.Position = $pos
            $data = $br.ReadBytes([int]$size)
            if ($data.Length -ne $size) { return 'a damaged directory' }
            $off = 0
            while ($off -lt $size) {
                if ($off + 4 -gt $size) { return 'a damaged directory' }
                $kind = [BitConverter]::ToUInt32($data, $off)
                if ($kind -eq 1) {
                    if ($off + 16 -gt $size) { return 'a damaged directory' }
                    $dpos = [int64][BitConverter]::ToUInt32($data, $off + 4)
                    $dsize = [int64][BitConverter]::ToUInt32($data, $off + 8)
                    $z = [Array]::IndexOf($data, [byte]0, $off + 16)
                    if ($z -lt 0) { return 'a damaged directory' }
                    $name = $latin.GetString($data, $off + 16, $z - $off - 16)
                    [void]$todo.Add(@($dpos, $dsize, "$prefix$name/"))
                    $off = $z + 1
                } elseif ($kind -eq 0) {
                    if ($off + 28 -gt $size) { return 'a damaged directory' }
                    $rpos = [int64][BitConverter]::ToUInt32($data, $off + 4)
                    $rlen = [int64][BitConverter]::ToUInt32($data, $off + 8)
                    $nkeys = [int64][BitConverter]::ToUInt32($data, $off + 24)
                    $ext = ''
                    for ($i = 3; $i -ge 0; $i--) {
                        $b = $data[$off + 20 + $i]
                        if ($b -ne 0 -or $ext) { $ext += [char]$b }
                    }
                    $z = [Array]::IndexOf($data, [byte]0, $off + 28)
                    if ($z -lt 0) { return 'a damaged directory' }
                    $name = $latin.GetString($data, $off + 28, $z - $off - 28)
                    $z = [Array]::IndexOf($data, [byte]0, $z + 1)      # the comment
                    if ($z -lt 0) { return 'a damaged directory' }
                    $off = $z + 1 + 4 * $nkeys
                    $full = "$prefix$name"
                    if ($ext) { $full += '.' + $ext.ToLowerInvariant() }
                    if ($rpos + $rlen -gt $end) { return "$full goes past the end" }
                    $out[$full.ToLowerInvariant()] = @($full, $rpos, $rlen)
                } else {
                    return 'a damaged directory'
                }
            }
        }
        return $out
    } finally {
        $fs.Close()
    }
}

# Are the $n bytes at $pos of the file all zeros?
function Test-Zeros($path, $pos, $n) {
    $fs = [IO.File]::OpenRead($path)
    try {
        $fs.Position = $pos
        $buf = New-Object byte[] (1MB)
        while ($n -gt 0) {
            $got = $fs.Read($buf, 0, [int][Math]::Min([int64]$n, [int64]$buf.Length))
            if ($got -le 0) { return $true }
            if ($latin.GetString($buf, 0, $got) -match '[^\x00]') { return $false }
            $n -= $got
        }
        return $true
    } finally {
        $fs.Close()
    }
}

function Get-GamePath($name) {
    return Join-Path $here ($name.Replace('/', [IO.Path]::DirectorySeparatorChar))
}

# --prepare (the list's P and O lines): zeros over the named resources of
# each archive, in a copy that then replaces it; the live settings from the
# shipped ones.
function Invoke-Prepare {
    $bad = 0
    foreach ($l in $lines) {
        $p = $l.Split(' ')
        if ($p[0] -eq 'P') {
            $name = $p[1]
            $names = $p[4..($p.Count - 1)]
            $path = Get-GamePath $name
            if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { Write-Host "$name`: not here (skipped)"; continue }
            $ents = Get-RezEntries $path
            if ($ents -is [string]) { Write-Host "$name`: $ents" -ForegroundColor Red; $bad++; continue }
            $lack = @($names | Where-Object { -not $ents.ContainsKey($_.ToLowerInvariant()) })
            if ($lack.Count) {
                Write-Host "$name`: it has no $($lack -join ', '): not an archive this script knows" -ForegroundColor Red
                $bad++
                continue
            }
            $todo = @()
            foreach ($n in $names) {
                $e = $ents[$n.ToLowerInvariant()]
                if (-not (Test-Zeros $path $e[1] $e[2])) { $todo += , $e }
            }
            if ($todo.Count -eq 0) { Write-Host "$name`: prepared"; continue }
            $part = "$path.part"
            [IO.File]::Copy($path, $part, $true)
            $fs = [IO.File]::Open($part, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite)
            try {
                $zero = New-Object byte[] (1MB)
                foreach ($e in $todo) {
                    $fs.Position = $e[1]
                    $left = [int64]$e[2]
                    while ($left -gt 0) {
                        $k = [int][Math]::Min($left, [int64]$zero.Length)
                        $fs.Write($zero, 0, $k)
                        $left -= $k
                    }
                }
            } finally {
                $fs.Close()
            }
            Move-Item -LiteralPath $part -Destination $path -Force
            Write-Host "$name`: zeroed $(($todo | ForEach-Object { $_[0] }) -join ', ')"
        } elseif ($p[0] -eq 'O') {
            $live = Get-GamePath $p[1]
            $src = Get-GamePath $p[2]
            if ((Test-Path -LiteralPath $live) -or -not (Test-Path -LiteralPath $src -PathType Leaf)) { continue }
            $dir = Split-Path -Parent $live
            if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
            [IO.File]::Copy($src, "$live.part", $true)
            Move-Item -LiteralPath "$live.part" -Destination $live -Force
            Write-Host "$($p[1]): made from $($p[2])"
        }
    }
    $save = Join-Path $here 'Save'
    if (-not (Test-Path -LiteralPath $save)) { New-Item -ItemType Directory -Path $save | Out-Null }
    return ($bad -eq 0)
}

# --verify: RETAIL.sha256 lists the retail files, as --prepare leaves them.
function Invoke-Verify {
    $ok = 0
    $miss = 0
    $diff = 0
    $list = Join-Path $here 'RETAIL.sha256'
    if (-not (Test-Path -LiteralPath $list -PathType Leaf)) {
        Write-Host 'RETAIL.sha256 is not here' -ForegroundColor Red
        return $false
    }
    Write-Host 'RETAIL.sha256:'
    foreach ($l in [IO.File]::ReadAllLines($list)) {
        $m = [regex]::Match($l, '^([0-9a-f]{64}) [ *](.+?)\r?$')
        if (-not $m.Success) { continue }
        $rel = $m.Groups[2].Value
        $path = Get-GamePath $rel
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            Write-Host "  MISSING    $rel" -ForegroundColor Red
            $miss++
        } elseif ((Get-Sha256 $path) -ne $m.Groups[1].Value) {
            Write-Host "  DIFFERENT  $rel" -ForegroundColor Red
            $diff++
        } else {
            Write-Host "  OK         $rel"
            $ok++
        }
    }
    Write-Host "verify: $ok OK, $miss MISSING, $diff DIFFERENT"
    if ($miss + $diff) {
        Write-Host 'Some retail files are not correct. docs\INSTALL.md ("Manual install") tells what to do.' -ForegroundColor Red
        return $false
    }
    Write-Host 'verify: all the retail files are correct.' -ForegroundColor Green
    return $true
}

if ($mode -eq 'prepare') { if (Invoke-Prepare) { exit 0 } else { exit 1 } }
if ($mode -eq 'verify') { if (Invoke-Verify) { exit 0 } else { exit 1 } }

# This folder: the release unpacked, and nothing else? (linux-install.sh's
# check_dir.) SHA256SUMS lists every file the archive holds. Each must be
# here as it was shipped, and nothing may be here that is neither that nor
# a file this script writes (the list's F lines), nor what the game writes
# as it runs (saves, profiles, settings, logs, screenshots, the launcher's
# command file, mods) nor a disc image or the update. Names compare without
# case, as Windows does (a hashtable's keys and -like do).
$sumsPath = Join-Path $here 'SHA256SUMS'
if (-not (Test-Path -LiteralPath $sumsPath -PathType Leaf)) {
    Fail 'SHA256SUMS is missing: run windows-install.bat in the folder the release unpacked to'
}
$sums = @{}
foreach ($l in [IO.File]::ReadAllLines($sumsPath)) {
    if ($l.Length -gt 66) { $sums[$l.Substring(66)] = $l.Substring(0, 64) }
}
$writes = @{}
foreach ($l in $lines) {
    if ($l.StartsWith('F ')) { $writes[$l.Split(' ')[1]] = $true }
}
Write-Host 'checking this folder ...'
$bad = @()
foreach ($rel in $sums.Keys) {
    if ($writes.ContainsKey($rel)) { continue }          # this script writes it
    $path = Join-Path $here ($rel.Replace('/', [IO.Path]::DirectorySeparatorChar))
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { $bad += "missing: $rel" }
    elseif ((Get-Sha256 $path) -ne $sums[$rel]) { $bad += "changed: $rel" }
}
$extra = @()
$top = @('SHA256SUMS', 'autoexec.cfg', 'display.cfg', 's_autoexec.cfg', 'launchcmds.txt',
         'run-cmds.txt', 'BanList.txt', 'nolf2-update_1x3.exe')
$anywhere = @('Save/*', 'Profiles/*', 'custom/Mods/*', 'custom/Resources/*', '*.part')
$topPatterns = @('*.log', '*.bmp', '*.tga', '*.iso', '*.bin', '*.cue', '*.zip')
$hereLength = $here.TrimEnd('\', '/').Length + 1
foreach ($f in @(Get-ChildItem -LiteralPath $here -Recurse -File -Force)) {
    $rel = $f.FullName.Substring($hereLength).Replace('\', '/')
    if ($sums.ContainsKey($rel) -or $writes.ContainsKey($rel)) { continue }
    if ($top -contains $rel) { continue }
    if (@($anywhere | Where-Object { $rel -like $_ }).Count) { continue }
    if (@('Thumbs.db', 'desktop.ini', '.DS_Store') -contains $f.Name) { continue }
    if (-not $rel.Contains('/') -and @($topPatterns | Where-Object { $rel -like $_ }).Count) { continue }
    $extra += $rel
}
if ($bad.Count -or $extra.Count) {
    Write-Host ''
    Write-Host 'windows-install: this folder is not just this release, unpacked:' -ForegroundColor Red
    foreach ($b in $bad) { Write-Host "  $b" }
    foreach ($e in ($extra | Select-Object -First 20)) { Write-Host "  not part of it: $e" }
    if ($extra.Count -gt 20) { Write-Host "  ... and $($extra.Count - 20) more files not part of it" }
    Write-Host ''
    Write-Host 'The release is the whole game, not a patch: do not copy it over another'
    Write-Host 'installation, or over an older release. Unpack it into a new, empty'
    Write-Host 'folder and run windows-install.bat there. (Your saved games and profiles'
    Write-Host 'are in the old folder''s Save and Profiles folders: copy them across'
    Write-Host 'afterwards.)'
    exit 1
}

# The images (D: a disc's .iso), their redump .bin sizes (R) and the sets
# the game installs from (S <name> <id>...).
$imgs = @{}
$sets = @()
foreach ($l in $lines) {
    $p = $l.Split(' ')
    if ($p[0] -eq 'D') {
        $imgs[$p[1]] = @{ Size = [int64]$p[2]; Sha = $p[3]; Name = $l.Split(' ', 5)[4]; Raw = [int64]-1; Path = $null }
    } elseif ($p[0] -eq 'R') {
        $imgs[$p[1]].Raw = [int64]$p[2]
    } elseif ($p[0] -eq 'S') {
        $sets += , @($p[1..($p.Count - 1)])
    }
}
function Test-Complete {
    foreach ($s in $sets) {
        $ok = $true
        foreach ($id in $s[1..($s.Count - 1)]) { if (-not $imgs[$id].Path) { $ok = $false } }
        if ($ok) { return $true }
    }
    return $false
}

# A redump image: a .bin, or the one .bin of a .zip, of 2352-byte MODE1 or
# MODE2 sectors. Open-Raw gives @(size, stream) (stream $null with -SizeOnly);
# a .zip without exactly one .bin has size 0, so it matches no disc.
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Open-Raw($path, [switch]$SizeOnly) {
    if ($path.ToLowerInvariant().EndsWith('.zip')) {
        try { $zip = [IO.Compression.ZipFile]::OpenRead($path) } catch { return @([int64]0, $null) }
        $bins = @($zip.Entries | Where-Object { $_.FullName.ToLowerInvariant().EndsWith('.bin') })
        if ($bins.Count -ne 1) { $zip.Dispose(); return @([int64]0, $null) }
        if ($SizeOnly) { $size = $bins[0].Length; $zip.Dispose(); return @($size, $null) }
        return @($bins[0].Length, $bins[0].Open())
    }
    $size = ([IO.FileInfo]$path).Length
    if ($SizeOnly) { return @($size, $null) }
    return @($size, [IO.File]::OpenRead($path))
}

# The .iso of a redump image: the 2048 bytes of user data of each sector,
# after its 16-byte sync and header -- and, on a MODE2 track (the USA
# discs; the European ones are MODE1), its 8-byte subheader.
function Convert-Raw($path, $out) {
    $r = Open-Raw $path
    $src = $r[1]
    $dst = [IO.File]::Create($out)
    try {
        $S = 2352
        $buf = New-Object byte[] ($S * 512)
        $k = 0
        while ($true) {
            $have = 0
            while ($have -lt $buf.Length) {       # a zip stream can read short
                $n = $src.Read($buf, $have, $buf.Length - $have)
                if ($n -le 0) { break }
                $have += $n
            }
            if ($have -eq 0) { break }
            if ($have % $S) { Fail "$(Split-Path -Leaf $path): not whole 2352-byte sectors" }
            # the track's mode, as its first sector's header gives it
            if ($k -eq 0) { if ($buf[15] -eq 2) { $k = 24 } else { $k = 16 } }
            for ($i = 0; $i -lt $have; $i += $S) { $dst.Write($buf, $i + $k, 2048) }
            if ($have -lt $buf.Length) { break }
        }
    } finally {
        $dst.Close()
        $src.Close()
    }
}

# Which image a file is, if any: by size, then SHA-256 (computed once).
function Use-Image($path, $label) {
    $size = ([IO.FileInfo]$path).Length
    $sum = $null
    foreach ($id in @($imgs.Keys)) {
        $d = $imgs[$id]
        if ($d.Path -or $size -ne $d.Size) { continue }
        if (-not $sum) {
            Write-Host "checking $label ..."
            $sum = Get-Sha256 $path
        }
        if ($sum -eq $d.Sha) {
            $d.Path = $path
            Write-Host "  $($d.Name)"
            return $true
        }
    }
    if ($sum) { Write-Host '  the size of an image, but not its contents (a bad copy?)' }
    return $false
}

if (-not $Images -or $Images.Count -eq 0) {
    # .iso first: one is used as it is, the others need converting.
    $Images = @()
    $up = Split-Path -Parent $here
    foreach ($pat in '*.iso', '*.bin', '*.zip') {
        foreach ($dir in @($here, $up)) {
            if ($dir) { $Images += @(Get-ChildItem -LiteralPath $dir -Filter $pat -File | ForEach-Object { $_.FullName }) }
        }
    }
}
foreach ($img in $Images) {
    if (Test-Complete) { break }
    if (-not (Test-Path -LiteralPath $img -PathType Leaf)) { Fail "$img`: no such file" }
    $label = Split-Path -Leaf $img
    $lower = $img.ToLowerInvariant()
    if ($lower.EndsWith('.cue')) {
        $cue = [IO.File]::ReadAllText($img)
        $m = [regex]::Match($cue, '(?m)^\s*FILE\s+"([^"]+)"')
        if (-not $m.Success -or $cue -notmatch '(?i)TRACK\s+01\s+MODE[12]/2352') {
            Write-Host "  $label`: not a one-track MODE1/2352 or MODE2/2352 cue sheet; skipped"
            continue
        }
        $img = Join-Path (Split-Path -Parent $img) $m.Groups[1].Value
        if (-not (Test-Path -LiteralPath $img -PathType Leaf)) { Fail "$label names $($m.Groups[1].Value), which is not beside it" }
        $lower = '.bin'
    }
    if ($lower.EndsWith('.bin') -or $lower.EndsWith('.zip')) {
        $size = (Open-Raw $img -SizeOnly)[0]
        foreach ($id in @($imgs.Keys)) {
            $d = $imgs[$id]
            if ($d.Path -or $size -ne $d.Raw) { continue }
            $tmp = Join-Path $here ".disc-$($script:temps.Count).iso.part"
            $script:temps += $tmp
            Write-Host "converting $label to an .iso ..."
            Convert-Raw $img $tmp
            if (-not (Use-Image $tmp "$label (converted)")) { Remove-Item -LiteralPath $tmp -Force }
            break
        }
    } else {
        [void](Use-Image $img $label)
    }
}
if (-not (Test-Complete)) {
    Write-Host 'These are needed, and not all were found:' -ForegroundColor Red
    foreach ($s in $sets) {
        Write-Host "  $($s[0]):"
        foreach ($id in $s[1..($s.Count - 1)]) {
            $d = $imgs[$id]
            if ($d.Path) { Write-Host "    found:   $($d.Name)" }
            else { Write-Host "    missing: $($d.Name) ($($d.Size) bytes, SHA-256 $($d.Sha))" }
        }
    }
    Write-Host '  (a disc as an .iso, or redump''s .bin/.cue or .zip of it)'
    Fail 'drop both disc images on windows-install.bat, or put them in this folder'
}

# Raw deflate data, inflated: $count bytes of $buf from $off, into $dst
# from $at. Returns how many bytes it wrote.
function Expand-Deflate($buf, $off, $count, $dst, $at) {
    $ms = New-Object IO.MemoryStream
    $ms.Write($buf, $off, $count)
    $ms.Position = 0
    $z = New-Object IO.Compression.DeflateStream($ms, [IO.Compression.CompressionMode]::Decompress)
    $total = 0
    while ($true) {
        $n = $z.Read($dst, $at + $total, $dst.Length - $at - $total)
        if ($n -le 0) { break }
        $total += $n
    }
    $z.Close()
    return $total
}

# Each retail file (V <n> ...): the first way (W copy|is <id>:<offset>:<length>...)
# whose images are all here.
$ways = @{}
$vid = $null
foreach ($l in $lines) {
    $p = $l.Split(' ')
    if ($p[0] -eq 'V') { $vid = $p[1]; continue }
    if ($p[0] -ne 'W' -or $ways.ContainsKey($vid)) { continue }
    $ranges = @()
    $ok = $true
    foreach ($r in $p[2..($p.Count - 1)]) {
        $q = $r.Split(':')
        if (-not ($imgs.ContainsKey($q[0]) -and $imgs[$q[0]].Path)) { $ok = $false }
        $ranges += , @($q[0], [int64]$q[1], [int64]$q[2])
    }
    if ($ok) { $ways[$vid] = @{ Kind = $p[1]; Ranges = $ranges } }
}

$streams = @{}
foreach ($id in $imgs.Keys) { if ($imgs[$id].Path) { $streams[$id] = [IO.File]::OpenRead($imgs[$id].Path) } }

# A retail file being read, in order: its ranges, and (is) the chunk
# inflated last and how much of it is left.
function New-Reader($way) {
    return @{ Kind = $way.Kind; Ranges = $way.Ranges; Next = 0; Left = [int64]0; Src = $null
              Chunk = (New-Object byte[] 65536); At = 0; Have = 0 }
}
$raw = New-Object byte[] (65536)
# $count bytes of the ranges, joined, into $buf from $at.
function Read-Ranges($r, $buf, $at, $count) {
    while ($count -gt 0) {
        if ($r.Left -eq 0) {
            if ($r.Next -ge $r.Ranges.Count) { Fail 'a retail file ends early' }
            $q = $r.Ranges[$r.Next]
            $r.Next = $r.Next + 1
            $r.Src = $streams[$q[0]]
            $r.Src.Position = $q[1]
            $r.Left = $q[2]
        }
        $n = $r.Src.Read($buf, $at, [int][Math]::Min([int64]$count, [int64]$r.Left))
        if ($n -le 0) { Fail 'an image ended early' }
        $at += $n
        $count -= $n
        $r.Left -= $n
    }
}
# The next $count bytes of the retail file: to $dst (or dropped, $null).
function Read-File($r, $count, $dst) {
    while ($count -gt 0) {
        if ($r.Kind -eq 'copy') {
            $n = [int][Math]::Min([int64]$count, [int64]$raw.Length)
            Read-Ranges $r $raw 0 $n
            if ($dst) { $dst.Write($raw, 0, $n) }
            $count -= $n
            continue
        }
        if ($r.At -ge $r.Have) {
            Read-Ranges $r $raw 0 2
            $n = [int][BitConverter]::ToUInt16($raw, 0)
            Read-Ranges $r $raw 0 $n
            $r.Have = Expand-Deflate $raw 0 $n $r.Chunk 0
            $r.At = 0
        }
        $n = [int][Math]::Min([int64]$count, [int64]($r.Have - $r.At))
        if ($dst) { $dst.Write($r.Chunk, $r.At, $n) }
        $r.At += $n
        $count -= $n
    }
}

function Test-Done($path, $size, $sha) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return $false }
    if (([IO.FileInfo]$path).Length -ne $size) { return $false }
    return (Get-Sha256 $path) -eq $sha
}

$prepared = @{}
foreach ($l in $lines) {
    $p = $l.Split(' ')
    if ($p[0] -eq 'P') { $prepared[$p[1]] = @([int64]$p[2], $p[3]) }
}
$out = $null
$written = 0
$kept = 0
try {
    foreach ($l in $lines) {
        $p = $l.Split(' ')
        switch ($p[0]) {
            'F' {
                $name = $p[1]
                $dest = Get-GamePath $name
                $size = [int64]$p[2]
                $sha = $p[3]
                $part = "$dest.part"
                # an archive that --prepare prepared already (P) is in place too
                $skip = (Test-Done $dest $size $sha) -or ($prepared.ContainsKey($name) -and
                         (Test-Done $dest $prepared[$name][0] $prepared[$name][1]))
                if ($skip) { $kept++ } else {
                    Write-Host $name
                    if (-not $ways.ContainsKey($p[5])) { Fail "$name`: none of the images found has it" }
                    $dir = Split-Path -Parent $dest
                    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
                    $out = [IO.File]::Create($part)
                    $src = New-Reader $ways[$p[5]]
                }
            }
            'C' {
                if ($skip) { continue }
                Read-File $src ([int64]$p[1]) $out
            }
            'E' {
                if ($skip) { continue }
                $out.Close()
                $out = $null
                if (-not (Test-Done $part $size $sha)) {
                    Remove-Item -LiteralPath $part -Force
                    Fail "$name came out wrong (a disk error?); the files before it are in place"
                }
                Move-Item -LiteralPath $part -Destination $dest -Force
                $written++
            }
        }
    }
} finally {
    if ($out) { $out.Close() }
    foreach ($s in $streams.Values) { $s.Close() }
    Remove-Temps                    # once nothing has them open
}
Write-Host ''
Write-Host "copied: $written files written, $kept already in place."
# Then the same steps as the manual install: --prepare, then --verify.
Write-Host 'preparing ...'
if (-not (Invoke-Prepare)) { Fail 'could not prepare the archives' }
Write-Host 'verifying ...'
if (-not (Invoke-Verify)) { Fail 'the retail files are not correct' }

# The registry, in the legacy build only (the modern build's launcher plays
# from its own folder with no registry at all: docs/MODERN.md M-L6; its
# MANIFEST.txt lists its own binkw32.dll as EXT). The legacy build's
# launcher, NOLF2.exe, is the retail one, so the values are the retail
# installer's and the 1.3 update's (linux-run.sh writes them in its
# Wine prefix): it offers "Play" only when HKLM\SOFTWARE\Monolith
# Productions\No One Lives Forever 2\1.0 has an InstallDir (issue #1:
# without it, "Install", and an error), and builds the engine's command
# line from the rest:
#   * InstallDir: this folder (the launcher changes to it).
#   * ContentNum, ContentCommandLine0 and 1: the official map packs,
#     MapPack001.rez and MapPack002.rez, as their installers wrote them (the
#     launcher adds content before the updates).
#   * UpdateNum, UpdateCommandLine1: the archives it adds after its own: the
#     1.3 update's data, nolf2src.rez (where its installer put its archive)
#     -- and, after it, custom\ again, the game DLLs built from source
#     (nolf2cmds.txt has the same order).
#   * Disable Movies: on, with RAD's binkw32.dll (as linux-run.sh has it).
# Where: NOLF2.exe is a 32-bit program, so it reads HKLM\SOFTWARE through
# the 32-bit view (SOFTWARE\WOW6432Node on 64-bit Windows). Writing HKLM
# needs an administrator; run without one, that is skipped. NOLF2.exe has no
# manifest, so UAC runs it with registry virtualization: its reads of that
# key see HKCU\Software\Classes\VirtualStore\MACHINE\SOFTWARE\[WOW6432Node\]
# ... first (where its own writes go -- it writes its settings into the key
# on every exit), and that per-user copy needs no administrator. Both get the
# same values, so whichever the launcher reads agrees.
$modern = $false
$manifest = Join-Path $here 'MANIFEST.txt'
if ((Test-Path -LiteralPath $manifest) -and
    (Select-String -LiteralPath $manifest -Pattern '^EXT .*\tbinkw32\.dll$' -Quiet)) { $modern = $true }
$machine = $false
$user = $false
if (-not $modern) {
    $regKey = 'Monolith Productions\No One Lives Forever 2\1.0'
    function Set-GameKey($base, $path) {
        $k = $base.CreateSubKey($path)
        if (-not $k) { throw "cannot create $path" }
        try {
            $k.SetValue('InstallDir', $here, [Microsoft.Win32.RegistryValueKind]::String)
            $k.SetValue('NetRegionCode', 'EN', [Microsoft.Win32.RegistryValueKind]::String)
            $k.SetValue('ContentNum', 2, [Microsoft.Win32.RegistryValueKind]::DWord)
            $k.SetValue('ContentCommandLine0', '-rez MapPack001.rez', [Microsoft.Win32.RegistryValueKind]::String)
            $k.SetValue('ContentCommandLine1', '-rez MapPack002.rez', [Microsoft.Win32.RegistryValueKind]::String)
            $k.SetValue('UpdateNum', 2, [Microsoft.Win32.RegistryValueKind]::DWord)
            $k.SetValue('UpdateCommandLine1', '-rez nolf2src.rez -rez custom', [Microsoft.Win32.RegistryValueKind]::String)
            $k.SetValue('Disable Movies', 1, [Microsoft.Win32.RegistryValueKind]::DWord)
        } finally {
            $k.Close()
        }
    }
    try {
        $hklm = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::LocalMachine,
                                                           [Microsoft.Win32.RegistryView]::Registry32)
        try { Set-GameKey $hklm "SOFTWARE\$regKey"; $machine = $true } finally { $hklm.Close() }
    } catch {
        $machine = $false            # not an administrator: the per-user copy only
    }
    $virtual = 'Software\Classes\VirtualStore\MACHINE\SOFTWARE\'
    $view = [Microsoft.Win32.RegistryView]::Default
    if ([Environment]::Is64BitOperatingSystem) {
        $virtual += 'WOW6432Node\'
        $view = [Microsoft.Win32.RegistryView]::Registry64   # as it is, from a 32-bit PowerShell too
    }
    try {
        $hkcu = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser, $view)
        try { Set-GameKey $hkcu "$virtual$regKey"; $user = $true } finally { $hkcu.Close() }
    } catch {
        $user = $false
    }
}

Write-Host ''
Write-Host 'done. Start the game with NOLF2.exe' -ForegroundColor Green
if ($modern) {
    # (nothing to register)
} elseif ($machine) {
    Write-Host 'The game is registered for all users of this PC.'
} elseif ($user) {
    Write-Host 'The game is registered for this Windows user (to register it for all users,'
    Write-Host 'run windows-install.bat again as an administrator).'
} else {
    Write-Host 'Could not write the game into the registry: NOLF2.exe may offer only "Install".' -ForegroundColor Yellow
}
exit 0
