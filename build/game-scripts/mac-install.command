#!/usr/bin/perl
# mac-install.command -- install the game data from your NOLF2 discs, on a
# Mac (to play the game with CrossOver, or another Wine).
#
#   Double-click it in Finder with the disc images in this folder (or the
#   one above it), or in Terminal:
#   ./mac-install.command <disc image> <disc image>
#   ./mac-install.command --prepare   (prepares the retail files that you
#                                      copied here yourself)
#   ./mac-install.command --verify    (checks the retail files here)
#
# The images are the two discs of No One Lives Forever 2 -- the European or
# the USA release -- in either order, each as any of
#
#   .iso   a plain image (2048-byte sectors), e.g. your own rip
#   .bin   a raw image (2352-byte sectors, e.g. redump's), or its .cue
#   .zip   a .zip that holds one such .bin (and its .cue)
#
# The data of Sierra's free English 1.3 update comes with the release
# (nolf2src.rez and the shipped settings).
#
# What linux-install.sh does: first it checks that this folder is the
# release unpacked, and nothing else (SHA256SUMS; it refuses a release
# copied over another installation). A .bin, .cue or .zip is then converted
# to a temporary .iso in this folder (about 0.6 GB a disc, removed at the
# end). It checks each image's SHA-256, copies the game's data out of them
# into this folder -- the .rez archives, the movies, and Bink and the
# Microsoft runtime where this build uses them -- and checks every file it
# writes. Then it does what --prepare and --verify do. Nothing is installed
# or run from the discs, and nothing else is changed. It can be run again:
# a file already in place is checked and kept, and saves, profiles,
# settings, logs and screenshots are left alone.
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
# span both discs. This needs only the Perl every Mac has (/usr/bin/perl,
# with its own modules: Compress::Raw::Zlib inflates). The list of files,
# after this script's __END__, says for each one which bytes of which image
# it is made of (build/mkinstall.py).
use strict;
use warnings;
use Cwd qw(abs_path);
use File::Basename qw(basename dirname);
use File::Path qw(make_path);
use File::Find qw(find);
use Digest::SHA;
use Compress::Raw::Zlib;

$| = 1;
my $ME = 'mac-install';
my $HERE = dirname(abs_path($0));
my $CHUNK = 1 << 20;
my @TEMPS;    # converted images, removed however the script ends

sub cleanup { unlink grep { -e } @TEMPS; @TEMPS = (); }
END { cleanup(); }
$SIG{INT} = $SIG{TERM} = $SIG{HUP} = sub { cleanup(); exit 1; };
sub fail { print STDERR "\n$ME: $_[0]\n"; cleanup(); exit 1; }

sub sha256_file {
    my $d = Digest::SHA->new(256);
    $d->addfile($_[0], 'b') or fail("$_[0]: cannot read it");
    return $d->hexdigest;
}

# The list: every line after __END__ and its marker line.
my @data;
{
    my $m = <DATA>;
    defined $m && $m =~ /^__\w+_INSTALL_DATA__\r?\n\z/
        or fail('the file list is missing from the script');
    while (my $l = <DATA>) {
        $l =~ s/\r?\n\z//;
        push @data, $l if $l ne '';
    }
    @data && $data[0] =~ /^\w+INSTALL 3\z/
        or fail('the file list is not one this script reads');
}

my $MODE = 'install';
if (@ARGV && $ARGV[0] =~ /^-/) {
    my $o = shift @ARGV;
    if ($o eq '--prepare') { $MODE = 'prepare'; }
    elsif ($o eq '--verify') { $MODE = 'verify'; }
    else { print STDERR "$ME: $o: not an option (--prepare, --verify, or the disc images)\n"; exit 2; }
    if (@ARGV) { print STDERR "$ME: $o takes no arguments\n"; exit 2; }
}

# A REZ archive's resources, from its own directory: {lower-case name =>
# [name, offset, size]}, or a message. The header is 127 bytes of text,
# then the version (1), and the position and the size of the root
# directory. A directory is a list of entries: a directory (type 1, its
# position, size and time, its name) or a resource (type 0, its position,
# size, time, ID, type, number of keys, its name, its comment, its keys).
# The extension of a resource's name is its type, reversed ("LLD": .dll).
sub rez_entries {
    my ($fh) = @_;
    my $end = -s $fh;
    sysseek($fh, 0, 0);
    my $head = '';
    (sysread($fh, $head, 139) // 0) == 139 && index(substr($head, 0, 127), 'RezMgr') >= 0
        or return 'not a REZ archive';
    my ($version, $root, $rsize) = unpack('V3', substr($head, 127, 12));
    $version == 1 or return "REZ version $version, not 1";
    my (%out, %seen);
    my @todo = ([$root, $rsize, '']);
    while (my $d = pop @todo) {
        my ($pos, $size, $prefix) = @$d;
        next if $size == 0;            # an empty directory (GAME.REZ has some)
        return 'a damaged directory' if $pos + $size > $end || $seen{"$pos:$size"}++;
        sysseek($fh, $pos, 0);
        my $data = '';
        (sysread($fh, $data, $size) // -1) == $size or return 'a damaged directory';
        my $off = 0;
        while ($off < $size) {
            return 'a damaged directory' if $off + 4 > $size;
            my $kind = unpack('V', substr($data, $off, 4));
            my ($z, $name);
            if ($kind == 1) {
                return 'a damaged directory' if $off + 16 > $size;
                my ($dpos, $dsize) = unpack('V2', substr($data, $off + 4, 8));
                $z = index($data, "\0", $off + 16);
                return 'a damaged directory' if $z < 0;
                push @todo, [$dpos, $dsize, $prefix . substr($data, $off + 16, $z - $off - 16) . '/'];
                $off = $z + 1;
            } elsif ($kind == 0) {
                return 'a damaged directory' if $off + 28 > $size;
                my ($rpos, $rlen, undef, undef, $rtype, $nkeys) = unpack('V6', substr($data, $off + 4, 24));
                $z = index($data, "\0", $off + 28);
                return 'a damaged directory' if $z < 0;
                $name = substr($data, $off + 28, $z - $off - 28);
                $z = index($data, "\0", $z + 1);          # the comment
                return 'a damaged directory' if $z < 0;
                $off = $z + 1 + 4 * $nkeys;
                (my $ext = lc reverse pack('V', $rtype)) =~ s/^\0+//;
                my $full = $prefix . $name . (length $ext ? ".$ext" : '');
                return "$full goes past the end" if $rpos + $rlen > $end;
                $out{lc $full} = [$full, $rpos, $rlen];
            } else {
                return 'a damaged directory';
            }
        }
    }
    return \%out;
}

# Are the n bytes at pos all zeros?
sub zeros {
    my ($fh, $pos, $n) = @_;
    sysseek($fh, $pos, 0);
    while ($n > 0) {
        my $got = sysread($fh, my $b, $n < $CHUNK ? $n : $CHUNK);
        return 1 unless $got;
        return 0 if $b =~ /[^\0]/;
        $n -= $got;
    }
    return 1;
}

sub copy_file {
    my ($from, $to) = @_;
    open my $in, '<:raw', $from or fail("$from: cannot read it");
    open my $out, '>:raw', $to or fail("$to: cannot write it");
    while (1) {
        my $n = sysread($in, my $b, $CHUNK);
        defined $n or fail("$from: a read error");
        last if $n == 0;
        print $out $b or fail("$to: cannot write it (is the disk full?)");
    }
    close $in;
    close $out or fail("$to: cannot write it (is the disk full?)");
}

# --prepare (the list's P and O lines): zeros over the named resources of
# each archive, in a copy that then replaces it; the live settings from the
# shipped ones.
sub prepare {
    my $bad = 0;
    for (@data) {
        my @p = split / /;
        if ($p[0] eq 'P') {
            my ($name, @names) = ($p[1], @p[4 .. $#p]);
            my $path = "$HERE/$name";
            if (!-f $path) { print "$name: not here (skipped)\n"; next; }
            open my $fh, '<:raw', $path or fail("$path: cannot read it");
            my $ents = rez_entries($fh);
            if (!ref $ents) { print STDERR "$name: $ents\n"; $bad++; close $fh; next; }
            my @lack = grep { !$ents->{lc $_} } @names;
            if (@lack) {
                print STDERR "$name: it has no ", join(', ', @lack), ": not an archive this script knows\n";
                $bad++; close $fh; next;
            }
            my @todo = grep { !zeros($fh, $_->[1], $_->[2]) } map { $ents->{lc $_} } @names;
            close $fh;
            if (!@todo) { print "$name: prepared\n"; next; }
            my $part = "$path.part";
            copy_file($path, $part);
            open my $out, '+<:raw', $part or fail("$part: cannot write it");
            for my $t (@todo) {
                my ($pos, $n) = @$t[1, 2];
                sysseek($out, $pos, 0) or fail("$part: cannot seek");
                while ($n > 0) {
                    my $k = $n < $CHUNK ? $n : $CHUNK;
                    (syswrite($out, "\0" x $k) // -1) == $k or fail("$part: cannot write it (is the disk full?)");
                    $n -= $k;
                }
            }
            close $out or fail("$part: cannot write it (is the disk full?)");
            rename($part, $path) or fail("$path: cannot move it into place");
            print "$name: zeroed ", join(', ', map { $_->[0] } @todo), "\n";
        } elsif ($p[0] eq 'O') {
            my ($live, $src) = ("$HERE/$p[1]", "$HERE/$p[2]");
            next if -e $live || !-f $src;
            make_path(dirname($live));
            copy_file($src, "$live.part");
            rename("$live.part", $live) or fail("$live: cannot move it into place");
            print "$p[1]: made from $p[2]\n";
        }
    }
    make_path("$HERE/Save");
    return $bad == 0;
}

# --verify: RETAIL.sha256 lists the retail files, as --prepare leaves them.
sub verify {
    my ($ok, $miss, $diff) = (0, 0, 0);
    open my $fh, '<', "$HERE/RETAIL.sha256"
        or do { print STDERR "$ME: RETAIL.sha256 is not here\n"; return 0; };
    my @rows;
    while (my $l = <$fh>) {
        $l =~ s/\r?\n\z//;
        push @rows, [$1, $2] if $l =~ /^([0-9a-f]{64}) [ *](.+)\z/;
    }
    close $fh;
    print "RETAIL.sha256:\n";
    for my $r (@rows) {
        my ($sum, $path) = @$r;
        if (!-f "$HERE/$path") { print "  MISSING    $path\n"; $miss++; }
        elsif (sha256_file("$HERE/$path") ne $sum) { print "  DIFFERENT  $path\n"; $diff++; }
        else { print "  OK         $path\n"; $ok++; }
    }
    print "verify: $ok OK, $miss MISSING, $diff DIFFERENT\n";
    if ($miss + $diff) {
        print STDERR "Some retail files are not correct. docs/INSTALL.md (\"Manual install\") tells what to do.\n";
        return 0;
    }
    print "verify: all the retail files are correct.\n";
    return 1;
}

exit(prepare() ? 0 : 1) if $MODE eq 'prepare';
exit(verify() ? 0 : 1) if $MODE eq 'verify';

# This folder: the release unpacked, and nothing else? (linux-install.sh's
# check_dir.) SHA256SUMS lists every file the archive holds. Each must be
# here as it was shipped, and nothing may be here that is neither that nor
# a file this script writes (the list's F lines), nor what the game writes
# as it runs (saves, profiles, settings, logs, screenshots, the launcher's
# command file, mods) nor a disc image or the update -- which is what
# copying the release over another installation, or over an older release,
# leaves. Names compare without case, as the Mac's file system does.
sub check_dir {
    my (%sum, %write, @bad, @extra);
    open my $fh, '<', "$HERE/SHA256SUMS"
        or fail('SHA256SUMS is missing: run the script in the folder the release unpacked to');
    while (my $l = <$fh>) {
        $l =~ s/\r?\n\z//;
        $sum{lc $2} = [$1, $2] if $l =~ /^([0-9a-f]{64}) [ *](.+)\z/;
    }
    close $fh;
    /^F (\S+) / and $write{lc $1} = 1 for @data;
    print "checking this folder ...\n";
    for my $k (sort keys %sum) {
        next if $write{$k};
        my ($s, $rel) = @{$sum{$k}};
        if (!-f "$HERE/$rel") { push @bad, "missing: $rel"; }
        elsif (sha256_file("$HERE/$rel") ne $s) { push @bad, "changed: $rel"; }
    }
    find({ no_chdir => 1, wanted => sub {
        return unless -f $_ || -l $_;
        (my $rel = $File::Find::name) =~ s/^\Q$HERE\E\///;
        my $k = lc $rel;
        return if $sum{$k} || $write{$k};
        return if $k =~ m{^(sha256sums|autoexec\.cfg|display\.cfg|s_autoexec\.cfg|launchcmds\.txt|run-cmds\.txt|banlist\.txt|nolf2-update_1x3\.exe)\z};
        return if $k =~ m{^(save|profiles|custom/mods|custom/resources)/};
        return if $k =~ m{\.part\z} || $k =~ m{(^|/)(thumbs\.db|desktop\.ini|\.ds_store)\z};
        return if $k !~ m{/} && $k =~ m{\.(log|bmp|tga|iso|bin|cue|zip)\z};   # top level only
        push @extra, $rel;
    } }, $HERE);
    return if !@bad && !@extra;
    print STDERR "\n$ME: this folder is not just this release, unpacked:\n";
    print STDERR "  $_\n" for @bad;
    my $n = 0;
    for (sort @extra) { print STDERR "  not part of it: $_\n" if ++$n <= 20; }
    print STDERR "  ... and ", $n - 20, " more files not part of it\n" if $n > 20;
    print STDERR "\nThe release is the whole game, not a patch: do not copy it over another\n",
                 "installation, or over an older release. Unpack it into a new, empty\n",
                 "folder and run mac-install.command there. (Your saved games and profiles\n",
                 "are in the old folder's Save and Profiles folders: copy those folders\n",
                 "across afterwards.)\n";
    exit 1;
}
check_dir();

# The images: their sizes and checksums, and the sets the game installs
# from (a name, then its images).
my (%SIZE, %SHA, %NAME, %RAW, %HAVE, @SETS);
for (@data) {
    if (/^D (\S+) (\d+) (\S+) (.*)\z/) { ($SIZE{$1}, $SHA{$1}, $NAME{$1}) = ($2, $3, $4); }
    elsif (/^R (\S+) (\d+)\z/) { $RAW{$1} = $2; }
    elsif (/^S (\S+) (.*)\z/) { push @SETS, [$1, split / /, $2]; }
}

# Is there a set every image of which is found?
sub complete {
    SET: for my $s (@SETS) {
        my (undef, @ids) = @$s;
        $HAVE{$_} or next SET for @ids;
        return 1;
    }
    return 0;
}

# A .zip's members from its central directory: (name, method, packed size,
# size, offset of the local header) of each. Not zip64: redump's discs fit.
sub zip_members {
    my ($path) = @_;
    open my $fh, '<:raw', $path or return ();
    my $len = -s $fh;
    my $tail = $len < 65557 ? $len : 65557;
    sysseek($fh, $len - $tail, 0);
    sysread($fh, my $buf, $tail);
    my $at = rindex($buf, "PK\x05\x06");
    return () if $at < 0 || length($buf) - $at < 22;
    my ($count, $cdsize, $cdoff) = unpack('x10 v V V', substr($buf, $at, 22));
    sysseek($fh, $cdoff, 0);
    (sysread($fh, my $cd, $cdsize) // -1) == $cdsize or return ();
    my (@m, $p);
    $p = 0;
    for (1 .. $count) {
        last if substr($cd, $p, 4) ne "PK\x01\x02";
        my ($method, $packed, $size, $nlen, $xlen, $clen, $local) =
            unpack('x10 v x8 V V v v v x8 V', substr($cd, $p, 46));
        push @m, [substr($cd, $p + 46, $nlen), $method, $packed, $size, $local];
        $p += 46 + $nlen + $xlen + $clen;
    }
    close $fh;
    return @m;
}

# The one .bin of a .zip, or undef (then the .zip is not a disc).
sub zip_bin {
    my @bins = grep { $_->[0] =~ /\.bin\z/i } zip_members($_[0]);
    return @bins == 1 ? $bins[0] : undef;
}

# A redump image's raw (2352-byte sector) size: a .bin's, or a .zip's .bin's.
sub raw_size {
    my ($f) = @_;
    if ($f =~ /\.zip\z/i) { my $b = zip_bin($f); return $b ? $b->[3] : 0; }
    return -s $f;
}

# A reader of a redump image's raw bytes: a code ref giving up to n bytes
# (fewer only at the end).
sub raw_reader {
    my ($f) = @_;
    open my $fh, '<:raw', $f or fail("$f: cannot read it");
    if ($f !~ /\.zip\z/i) {
        return sub { my $n = sysread($fh, my $b, $_[0]); defined $n or fail("$f: a read error"); $b };
    }
    my $m = zip_bin($f) or fail("$f: not one .bin in it");
    my ($name, $method, $packed, undef, $local) = @$m;
    sysseek($fh, $local, 0);
    my $h;
    (sysread($fh, $h, 30) // 0) == 30 && substr($h, 0, 4) eq "PK\x03\x04" or fail("$f: a damaged .zip");
    my ($nlen, $xlen) = unpack('x26 v v', $h);
    sysseek($fh, $local + 30 + $nlen + $xlen, 0);
    my $left = $packed;
    my $inf;
    if ($method == 8) {
        ($inf) = Compress::Raw::Zlib::Inflate->new(-WindowBits => -MAX_WBITS, -Bufsize => 1 << 20);
        $inf or fail("$f: cannot inflate it");
    } elsif ($method != 0) {
        fail("$f: $name is compressed in a way this script cannot read (method $method)");
    }
    my $out = '';
    return sub {
        my ($want) = @_;
        while (length($out) < $want && $left > 0) {
            my $n = sysread($fh, my $b, $left < $CHUNK ? $left : $CHUNK);
            defined $n && $n > 0 or fail("$f: the .zip ended early");
            $left -= $n;
            if ($inf) {
                my $st = $inf->inflate($b, my $o);
                $st == Z_OK || $st == Z_STREAM_END or fail("$f: a damaged .zip ($st)");
                $out .= $o;
            } else { $out .= $b; }
        }
        return substr($out, 0, $want, '');
    };
}

# The .iso of a redump image: the 2048 bytes of user data of each sector,
# after the 16-byte sync and header (MODE1, the European discs) and the
# 8-byte subheader of MODE2 (the USA ones), the track's mode as its first
# sector's header gives it.
sub convert {
    my ($f, $to) = @_;
    my $read = raw_reader($f);
    open my $out, '>:raw', $to or fail("$to: cannot write it");
    my ($S, $k) = (2352, undef);
    while (1) {
        my $buf = $read->($S * 512);
        last if $buf eq '';
        length($buf) % $S == 0 or fail(basename($f) . ': not whole 2352-byte sectors');
        $k //= ord(substr($buf, 15, 1)) == 2 ? 24 : 16;
        my $o = '';
        for (my $i = 0; $i < length($buf); $i += $S) { $o .= substr($buf, $i + $k, 2048); }
        print $out $o or fail("$to: cannot write it (is the disk full?)");
    }
    close $out or fail("$to: cannot write it (is the disk full?)");
}

# take(file, label): which image a file is, if any (by size, then SHA-256).
sub take {
    my ($f, $label) = @_;
    my $size = -s $f;
    my $sum;
    for my $id (sort keys %SIZE) {
        next if $HAVE{$id} || $size != $SIZE{$id};
        if (!defined $sum) {
            print "checking $label ...\n";
            $sum = sha256_file($f);
        }
        if ($sum eq $SHA{$id}) {
            $HAVE{$id} = $f;
            print "  $NAME{$id}\n";
            return 1;
        }
    }
    print "  the size of an image, but not its contents (a bad copy?)\n" if defined $sum;
    return 0;
}

my @candidates = @ARGV;
if (!@candidates) {
    # .iso first: one is used as it is, the others need converting.
    for my $ext ('iso', 'bin', 'zip') {
        for my $dir ($HERE, dirname($HERE)) {
            opendir(my $dh, $dir) or next;
            push @candidates, map { "$dir/$_" } sort grep { /\.\Q$ext\E\z/i && -f "$dir/$_" } readdir $dh;
            closedir $dh;
        }
    }
}
for my $f (@candidates) {
    last if complete();
    -f $f or fail("$f: no such file");
    my $label = basename($f);
    if ($f =~ /\.cue\z/i) {
        open my $fh, '<', $f or fail("$f: cannot read it");
        my $cue = do { local $/; <$fh> };
        close $fh;
        my ($bin) = $cue =~ /^\s*FILE\s*"([^"]+)"/m;
        if (!defined $bin || $cue !~ /TRACK\s*01\s*MODE[12]\/2352/i) {
            print "  $label: not a one-track MODE1/2352 or MODE2/2352 cue sheet; skipped\n";
            next;
        }
        $f = dirname($f) . "/$bin";
        -f $f or fail("$label names $bin, which is not beside it");
    }
    if ($f =~ /\.(cue|bin|zip)\z/i) {
        my $size = raw_size($f);
        for my $id (sort keys %RAW) {
            next if $HAVE{$id} || $size != $RAW{$id};
            my $tmp = "$HERE/.disc-" . scalar(@TEMPS) . ".iso.part";
            push @TEMPS, $tmp;
            print "converting $label to an .iso ...\n";
            convert($f, $tmp);
            take($tmp, "$label (converted)") or unlink $tmp;
            last;
        }
    } else {
        take($f, $label);
    }
}
if (!complete()) {
    print STDERR "$ME: these are needed, and not all were found:\n";
    for my $s (@SETS) {
        my ($name, @ids) = @$s;
        print STDERR "  $name:\n";
        for my $id (@ids) {
            if ($HAVE{$id}) { print STDERR "    found:   $NAME{$id}\n"; next; }
            print STDERR "    missing: $NAME{$id} ($SIZE{$id} bytes, SHA-256 $SHA{$id})\n";
        }
    }
    print STDERR "  (a disc as an .iso, or redump's .bin/.cue or .zip of it)\n",
                 "\nPut them in this folder and run it again, or give them to it in Terminal:\n",
                 "./mac-install.command nolf2-disc1.zip nolf2-disc2.zip\n";
    exit 1;
}

# A raw deflate stream (one InstallShield chunk), inflated.
sub inflate_raw {
    my ($in) = @_;
    my ($inf) = Compress::Raw::Zlib::Inflate->new(-WindowBits => -MAX_WBITS, -Bufsize => 1 << 16);
    $inf or fail('cannot inflate');
    my $st = $inf->inflate($in, my $out);
    $st == Z_STREAM_END or fail("a compressed block does not inflate ($st)");
    return $out;
}

# The ways to read each retail file: the first whose images are all here.
my (%ways, $vid);
for (@data) {
    my @p = split / /;
    if ($p[0] eq 'V') { $vid = $p[1]; }
    elsif ($p[0] eq 'W' && !$ways{$vid}) {
        my @r = map { [split /:/] } @p[2 .. $#p];
        next if grep { !$HAVE{$_->[0]} } @r;
        $ways{$vid} = [$p[1], \@r];
    }
}

# A retail file's bytes, in order: a code ref giving the next piece, or
# undef at the end.
my %streams;
sub ranges_reader {
    my @r = map { [@$_] } @{$_[0]};
    return sub {
        while (@r) {
            my $x = $r[0];
            my ($id, $off, $n) = @$x;
            if ($n == 0) { shift @r; next; }
            my $fh = $streams{$id};
            if (!$fh) { open($fh, '<:raw', $HAVE{$id}) or fail("$HAVE{$id}: cannot read it"); $streams{$id} = $fh; }
            sysseek($fh, $off, 0) or fail("$HAVE{$id}: cannot seek");
            my $got = sysread($fh, my $b, $n < $CHUNK ? $n : $CHUNK);
            defined $got && $got > 0 or fail("$HAVE{$id} ended early");
            $x->[1] += $got;
            $x->[2] -= $got;
            return $b;
        }
        return undef;
    };
}

# InstallShield 6: chunks of a 16-bit length and a raw deflate stream.
sub inflate_reader {
    my $src = ranges_reader($_[0]);
    my $buf = '';
    my $need = sub {
        while (length($buf) < $_[0]) {
            my $m = $src->();
            return 0 unless defined $m;
            $buf .= $m;
        }
        return 1;
    };
    return sub {
        return undef unless $need->(2);
        my $n = unpack('v', $buf);
        $need->(2 + $n) or fail('a compressed file ends early');
        my $out = inflate_raw(substr($buf, 2, $n));
        substr($buf, 0, 2 + $n, '');
        return $out;
    };
}

# The files.
sub ok {   # ok(path, size, sha): is the file there, and right?
    my ($p, $size, $sha) = @_;
    return -f $p && -s $p == $size && sha256_file($p) eq $sha;
}
my ($written, $kept, $skip) = (0, 0, 1);
my ($out, $name, $dest, $part, $size, $sha, $src, $sbuf);
# an archive that --prepare prepared already (P: its SHA-256 then) is in
# place too
my %prepared;
for (@data) { $prepared{$1} = [$2, $3] if /^P (\S+) (\d+) (\S+)/; }
# take n bytes of the retail file, and write them out
sub consume {
    my ($n, $write) = @_;
    while ($n > 0) {
        while ($sbuf eq '') {
            $sbuf = $src->();
            defined $sbuf or fail('a retail file ends early');
        }
        my $k = length($sbuf) < $n ? length($sbuf) : $n;
        if ($write) { print $out substr($sbuf, 0, $k) or fail("$part: cannot write it (is the disk full?)"); }
        substr($sbuf, 0, $k, '');
        $n -= $k;
    }
}
for (@data) {
    my @p = split / /;
    my $tag = $p[0];
    if ($tag eq 'F') {
        ($name, $size, $sha) = @p[1 .. 3];
        my $v = $p[5];
        $dest = "$HERE/$name";
        $part = "$dest.part";
        $skip = ok($dest, $size, $sha) || ($prepared{$name} && ok($dest, @{$prepared{$name}}));
        if ($skip) { $kept++; next; }
        print "$name\n";
        $ways{$v} or fail("$name: none of the images found has it");
        make_path(dirname($dest));
        open($out, '>:raw', $part) or fail("$part: cannot write it");
        my ($kind, $ranges) = @{$ways{$v}};
        $src = $kind eq 'copy' ? ranges_reader($ranges) : inflate_reader($ranges);
        $sbuf = '';
    } elsif ($skip || $tag !~ /^[CE]\z/) {
        next;
    } elsif ($tag eq 'C') {
        consume($p[1], 1);
    } elsif ($tag eq 'E') {
        close $out or fail("$part: cannot write it (is the disk full?)");
        if (!ok($part, $size, $sha)) {
            unlink $part;
            fail("$name came out wrong (a disk error?); the files before it are in place");
        }
        rename($part, $dest) or fail("$dest: cannot move it into place");
        $written++;
    }
}
close $_ for values %streams;
cleanup();                    # the converted images: not needed now
print "\ncopied: $written files written, $kept already in place.\n";
# Then the same steps as the manual install: --prepare, then --verify.
print "preparing ...\n";
prepare() or fail('could not prepare the archives');
print "verifying ...\n";
verify() or fail('the retail files are not correct');
print "\ndone. Play by running NOLF2.exe in CrossOver (or another Wine).\n";
# the legacy build (MANIFEST.txt has no EXT row for binkw32.dll): its
# launcher is the retail one, which reads the registry (linux-run.sh writes
# the values in its Wine prefix)
my $modern = 0;
if (open my $m, '<', "$HERE/MANIFEST.txt") {
    while (<$m>) { $modern = 1 if /^EXT .*\tbinkw32\.dll\r?$/; }
    close $m;
}
print "The legacy build's launcher needs the registry values of docs/INSTALL.md (\"Mac\").\n"
    unless $modern;
exit 0;
__END__
