# Installing and playing

This guide is for players. It explains how to get from a release download to
a running game. To build the game from source instead, see
[`BUILDING.md`](BUILDING.md).

## What to download

Each release has these archives, named for its version (`v0.1.0-alpha`, for
example):

| Archive | What it is |
|---|---|
| `nolf2src-<version>.tar.gz` | **The one you want.** The game built from source with the modern build's fixes and features ([`CHANGELOG.md`](../CHANGELOG.md)). |
| `nolf2src-debug-<version>.tar.gz` | The same with debug information. If the game crashes, it writes a backtrace to `nolf2src.log`. |

To try changes before the next release, there is the
[nightly](https://github.com/nolffan/nolf2src/releases/tag/nightly): the
latest `master`, rebuilt each time a change is merged and its builds pass.
Its archives are named for the commit they were built from,
`nolf2src-nightly-<commit>.tar.gz` and
`nolf2src-debug-nightly-<commit>.tar.gz` (the first seven digits of its
hash), and each unpacks to a directory of that name. It has had no testing
beyond the builds, so expect the occasional new bug; say in a bug report
that you are on a nightly, and which commit. It installs like any release.

The legacy build, the game built as it shipped (version 1.3), bugs
included, is kept for archive purposes and is not attached to releases. To
get it, build it ([`BUILDING.md`](BUILDING.md)); each build on GitHub
Actions also keeps it as an artifact for a while.

No game files of the discs are included. Each release has the data of
Sierra's free English 1.3 update and its two free multiplayer map packs
(`nolf2src.rez`, `MapPack001.rez`, `MapPack002.rez`, and the update's
shipped settings and default profile; `assets/README.md`), and our
binaries, complete: `Lithtech.exe` has the retail game's icon, as the
retail one does. Each archive has an installer for each platform
(`linux-install.sh`, `windows-install.bat`, `mac-install.command`). The
installer copies the rest of the game's data from your own disc images,
and checks every file that it writes. It reads the images. It does not run
a program from them. If you do not have the images that the installer
expects, you can copy the files from an installed game (see
[Manual install](#manual-install)).

**Each release is the whole game, not a patch.** For a first installation,
unpack it into a new, empty directory, then run the installer. The installer
checks this first and stops if the directory holds a file that the release
does not have (`SHA256SUMS` lists each file of the release).

**To upgrade, unpack the new release over your installed game.** Use the
same build (legacy or modern) as the installed game. Each archive holds one
directory with the name of its release, so put the files that are in that
directory into the directory of the installed game. On Linux:

```sh
tar xzf nolf2src-v0.1.0-alpha.tar.gz --strip-components=1 -C /path/to/installed/game
```

On Windows, unpack the archive, then copy the files in its directory into
the folder of the installed game, and replace the files that are there. Do
not run the installer with your disc images again: the release replaces
all of our files, and the files from your discs stay. Your saved games
(`Save`), your profiles (`Profiles`) and your settings (`autoexec.cfg`)
stay too: the release does not hold them. Then run the installer with
`--verify` (for example `./linux-install.sh --verify`) to check the files
from your discs (see [Checking the installation](#checking-the-installation)).

## What you need

- **The two discs of _No One Lives Forever 2: A Spy in H.A.R.M.'s Way_**,
  the European or the USA release, as disc images. These are the images the
  installer expects (the redump dumps of the discs):
  - Europe: `No One Lives Forever 2 - A Spy in H.A.R.M.'s Way (Europe)
    (Disc 1)`, redump ID 35959, and `... (Europe) (Disc 2)`, redump ID
    35960
  - USA: `No One Lives Forever 2 - A Spy in H.A.R.M.'s Way (USA) (Disc 1)`,
    redump ID 12883, and for Disc 2 either of redump's two dumps of it:
    `... (USA) (Disc 2) (Alt)`, redump ID 12882 (the one redump marks
    verified), or `... (USA) (Disc 2)`, redump ID 33578

  An image can be a plain `.iso` (your own rip), a raw `.bin` (or its
  `.cue`), or a `.zip` that holds one. A `.bin` or `.zip` is first
  converted to a temporary `.iso`, which needs about 0.6 GB of free space per
  disc; it is removed at the end. Other editions and dumps are not
  supported: the installer checks each image's checksum.
- **On Linux:** Wine with 32-bit support, or Proton (Steam), and `python3`.
- **On Windows:** nothing else. The installer uses the PowerShell that
  Windows 10 and 11 have, and the game is a 32-bit Windows program.
- **On a Mac:** CrossOver (or a different Wine) to play. The installer uses
  the Perl that macOS has.

## Linux

1. Unpack the archive into a new, empty directory (to upgrade, unpack it
   over the installed game instead, and skip step 2: see above):

   ```sh
   tar xzf nolf2src-v0.1.0-alpha.tar.gz    # the version you downloaded
   cd nolf2src-v0.1.0-alpha
   ```

   Each archive unpacks to a directory of its own name
   (`nolf2src-debug-v0.1.0-alpha` for the debug one).

2. Install the game data from your disc images, in either order:

   ```sh
   ./linux-install.sh /path/to/disc1.zip /path/to/disc2.zip
   ```

   With no arguments it looks for them in the game directory and the
   directory above it. It copies the files, then it does `--prepare` and
   `--verify` (see [Manual install](#manual-install)). You can run it
   again safely: files already in place are checked and kept, and your
   saves, profiles, settings, logs and screenshots are left alone.

3. Play:

   ```sh
   ./linux-run.sh
   ```

   This starts the game immediately with your saved settings. To open the
   launcher, run `WINEPREFIX=~/.wine-nolf2 wine NOLF2Launcher.exe` (use your
   chosen prefix if different). Its Display and Options buttons set the
   resolution, window mode and advanced options.

   The game uses its own Wine prefix, `~/.wine-nolf2`, which is created on
   the first run, so your own prefix is left alone. Arguments go to the
   game: `./linux-run.sh ++windowed 1` starts it in a window whatever
   Options > Display says. `./linux-run.sh --help` says more.

Sound needs Wine's audio to work on your machine (`winecfg`, Audio tab). The
music is DirectMusic, which Wine only partly implements; `linux-run.sh
--help` shows how to install Microsoft's DirectMusic into the game's prefix.

## Steam Deck and Proton

1. In Desktop Mode, unpack the archive and run `linux-install.sh` as above.
2. In Steam, use Games > Add a Non-Steam Game and pick the game directory's
   `NOLF2.exe`.
3. In the shortcut's Properties > Compatibility, force a Proton version.

The controller works as an Xbox-style pad (see [Controller](#controller)).
On the Steam Deck the modern build starts full screen at the Deck's own
1280x800 (Steam tells the game it runs on a Deck); Options > Display
changes it. These steps are untested so far.

## Windows

1. Unpack the archive into a new, empty folder (7-Zip and Windows 11's
   Explorer both open `.tar.gz`). To upgrade, copy the files in its folder
   over the installed game instead, and skip step 2 (see above).
2. Drop both disc images onto `windows-install.bat`, or put them in the
   game folder and double-click it.
3. Start `NOLF2.exe` to play immediately. Open `NOLF2Launcher.exe` for the
   interactive launcher and its settings.

The modern build's launcher plays the game in its own folder, with no
registry and no administrator needed.

The legacy build's launcher is the original one, which looks for the game
in the registry. In the legacy build `windows-install.bat` therefore also
registers the game the way the original installer did: for all users when
it runs as an administrator (right-click > Run as administrator), otherwise
for your Windows user only, which is enough for the launcher. If you move
the game folder, run `windows-install.bat` again (it checks the files and
keeps them).

Windows support has had less testing than Linux. The programs are not
signed, so SmartScreen may warn before the first start. If something goes
wrong, please report it.

### Troubleshooting on Windows

- **The launcher shows "Install" instead of "Play"**, and clicking it says
  it is "Unable to launch the setup program": the launcher did not find the
  game in the registry. Releases before this fix did not register it. Use a
  newer release: the modern build's launcher finds the game in its own
  folder and needs no registry; for the legacy build, run
  `windows-install.bat` again (with your images, as before; nothing is
  copied twice).
- **"Bad Image ... csh*.tmp is either not designed to run on Windows or it
  contains an error" (0xc000012f), then "Missing shell DLL cshell.dll"**:
  `Lithtech.exe` was started without `-rez custom` last. The game's own
  DLLs, built from source, are in the `custom` folder; the copies inside
  `GAMEDLL.REZ` are blanked out, and an archive later on the command
  line wins. To start the engine by hand in the legacy build, use the
  game's command file:

  ```bat
  Lithtech.exe -cmdfile nolf2cmds.txt
  ```

  or (either build) list the archives with `custom` last:

  ```bat
  Lithtech.exe -rez GAME.REZ -rez GAME2.REZ -rez GAMEDLL.REZ -rez SOUND.REZ -rez MapPack001.rez -rez MapPack002.rez -rez nolf2src.rez -rez custom +ScreenWidth 2560 +ScreenHeight 1440
  ```

  (`Engine.REZ` is opened by the engine itself.) Settings can follow the
  command file, e.g. `Lithtech.exe -cmdfile nolf2cmds.txt +ScreenWidth 2560
  +ScreenHeight 1440`. The launcher, `NOLF2Launcher.exe`, does this for you (it
  writes its command line to `launchcmds.txt`).

## Mac (CrossOver)

The game is a Windows program. On a Mac, it runs in CrossOver (or in a
different Wine). You install its data in macOS, with
`mac-install.command`.

1. Unpack the archive into a folder of its own: double-click it in
   Finder.
2. Put the two disc images into the game folder. Then double-click
   `mac-install.command`. It runs in a Terminal window, and it tells you
   when it is done.

   macOS can refuse to open the script, because you downloaded it and it
   is not signed. If this occurs, allow it in System Settings > Privacy &
   Security ("Open Anyway"). Or run it in Terminal. In Terminal, it can
   also take the images from a different folder:

   ```sh
   cd ~/Downloads/nolf2src-v0.1.0-alpha    # the game folder
   ./mac-install.command /path/to/disc1.zip /path/to/disc2.zip
   ```

3. In CrossOver, make a new bottle (Windows 10). Use Run Command in the
   bottle, go to the game folder, and run `NOLF2.exe`. "Save command as a
   launcher" keeps the command for the next time. The modern build starts
   the game immediately. To open the launcher, run `NOLF2Launcher.exe` in
   the same bottle.

The legacy build's launcher, `NOLF2.exe`, is the original one. It looks
for the game in the registry, and the bottle does not have these values.
In the legacy build, run `Lithtech.exe` with the archives in the bottle, as
[Troubleshooting on Windows](#troubleshooting-on-windows) shows.

We did not test the game in CrossOver yet. Please report how it works.

## Manual install

Use the manual install if you cannot use the installer with disc images.
For example:

- You have a different edition of the game (not the European or the USA
  discs above).
- You have the game installed already, from discs or from a different
  source, but you do not have the disc images.
- You have a different dump of the discs, which the installer does not
  identify.

In the manual install, you copy the retail files from an installed game
into the game directory yourself. Then the installer prepares them
(`--prepare`) and checks them (`--verify`). The result is the same as the
result of the installer with disc images.

1. Unpack the archive into a new, empty directory, as for the usual
   installation.
2. Copy each file of the tables below from your installed game into the
   game directory. The first column gives the path in the directory of the
   installed game. The second column gives the path in the game directory.
   Copy the files. Do not use links: `--prepare` changes two archives.
   The files are the same in version 1.0 and in version 1.3 of the game
   (the 1.3 update does not change them).
3. Prepare the files. This writes zeros over the retail game DLLs inside
   `GAMEDLL.REZ` (the game uses the DLLs built from source) and over the
   one Windows program file inside `GAME2.REZ`, and it makes `autoexec.cfg` and `Profiles/Default.prf` from
   the shipped settings (`autoexec.cfg.retail` and `Default.prf.retail`,
   which are in the archive). It finds the DLLs by name in the directory
   of each archive. A file that is prepared already does not change. Thus,
   you can do this step again.

   ```sh
   ./linux-install.sh --prepare          # Linux
   ./mac-install.command --prepare       # Mac, in Terminal
   windows-install.bat --prepare         # Windows, in a command prompt
   ```

4. Check the files:

   ```sh
   ./linux-install.sh --verify           # Linux
   ./mac-install.command --verify        # Mac, in Terminal
   windows-install.bat --verify          # Windows, in a command prompt
   ```

   `--verify` shows each file as `OK`, `MISSING` or `DIFFERENT`, and then
   a summary. If each file is `OK`, the installation is complete. Play as
   in the sections above.

If `--verify` shows `MISSING`, copy that file (step 2), and do steps 3 and
4 again. If `--verify` shows `DIFFERENT` after `--prepare`, the file is
not the file that this release expects. Your edition is not supported
(for example, a translated edition). Use the installer with the redump
images ([What you need](#what-you-need)).

`--prepare` does not write the registry. In the legacy build on Windows,
the launcher looks for the game in the registry (see [Windows](#windows)):
start the game with `Lithtech.exe`, as
[Troubleshooting on Windows](#troubleshooting-on-windows) shows.

The files of the game, from the directory of the installed game:

<!-- retail-files game -->
| Retail file (in the installed game) | Copy it to | Note |
|---|---|---|
| `Engine.REZ` | `Engine.REZ` |  |
| `GAME.REZ` | `GAME.REZ` |  |
| `GAME2.REZ` | `GAME2.REZ` | `--prepare` zeroes `TEX/INDIA/SURFREYES.dlm` |
| `GAMEDLL.REZ` | `GAMEDLL.REZ` | `--prepare` zeroes `CLIENTFX.fxd`, `CRES.dll`, `CSHELL.dll`, `SRES.dll`, `OBJECT.lto` |
| `Movies/foxlogo.bik` | `Movies/foxlogo.bik` |  |
| `Movies/lithlogo.bik` | `Movies/lithlogo.bik` |  |
| `Movies/ltlogo.bik` | `Movies/ltlogo.bik` |  |
| `Movies/sierralogo.bik` | `Movies/sierralogo.bik` |  |
| `SOUND.REZ` | `SOUND.REZ` |  |
<!-- end retail-files game -->

The Microsoft runtime, from the same directory:

<!-- retail-files runtime -->
| Retail file (in the installed game) | Copy it to | Note |
|---|---|---|
| `MFC42.DLL` | `MFC42.DLL` |  |
| `MFC42U.DLL` | `MFC42U.DLL` |  |
| `MSVCP60.DLL` | `MSVCP60.DLL` |  |
| `Msvcrt.dll` | `Msvcrt.dll` |  |
<!-- end retail-files runtime -->

The installer of a legacy archive also needs RAD's Bink (the modern build
has its own movie player):

<!-- retail-files legacy -->
| Retail file (in the installed game) | Copy it to | Note |
|---|---|---|
| `binkw32.dll` | `binkw32.dll` |  |
<!-- end retail-files legacy -->

`build/mkinstall.py` makes these tables from the same data as
`RETAIL.sha256`. Each build of the public archive compares them with this
file, and stops if they are different. To write them again, do
`python3 build/mkinstall.py <game directory> <output directory>
--write-doc`.

## Checking the installation

In the game directory, run the installer with `--verify` (see
[Manual install](#manual-install), step 4). It checks each retail file
against `RETAIL.sha256`.

You can also do the check with the usual tools. These files have the
standard `sha256sum` format:

```sh
sha256sum -c SHA256SUMS                  # our files: the files of the archive
sha256sum -c RETAIL.sha256               # the files from your discs
```

On a Mac, use `shasum -a 256 -c` in place of `sha256sum -c`.

- `SHA256SUMS` lists each file of the archive (our files). It passes
  immediately after you unpack the archive.
- `RETAIL.sha256` lists the files from your discs, after `--prepare`.
- The lists do not include the settings that the game writes again
  (`autoexec.cfg` and the profiles in `Profiles/`). The European and the
  USA discs give the same files. Thus, the lists are correct for each
  edition.

## First start

- **Screen.** The modern build starts the first time in a window, the
  largest that fits your desktop (16:9 sizes on a 16:9 desktop, e.g.
  1600x900 on a 1920x1080 one); on a Steam Deck, full screen at 1280x800.
  Choose the resolution and window mode in Options > Display (or the
  launcher's Display button). Window mode can be Full screen, Window or
  Borderless window, and the game starts as you last left it. Wide screens
  are supported: the view widens, and the menus and HUD keep their shape.
  The legacy build starts the first time at the resolution of the detail
  setting the launcher asks for (640x480 to 1024x768); full screen on
  Windows, a window with `linux-run.sh`.
- **Frame rate.** The game is limited to 240 frames a second by default.
  Options > Display > "Frame rate limit" offers 30 to 300 or none.
  Multiplayer always runs at 60 at most.
- **Field of view, antialiasing.** Also in Options > Display.
- **Crouch.** Retail's "Crouch toggle" control (Options > Controls >
  Configure controls) makes a press crouch and the next stand.

## Controller

An Xbox-style (XInput) controller works in the menus and in the game. That
is also what Steam Input makes of the Steam Deck's controls and of most other
pads.

- In the game, the left stick moves and the right stick looks; the triggers
  fire and zoom.
- In the menus, use the d-pad or a stick to move, A to choose and B to go
  back.
- Start opens the menu; A skips a cutscene.
- Options > Controls > Controller sets the look speed, inverted look and dead
  zones. Configure controls binds the buttons like keys.

So far the controller has been tested with a simulated pad only.

## Console and cheats

The game has no console you can open (the modern build's is still to come).
Variables and the engine's commands can be given on the command line
(`./linux-run.sh +ShowFramerate 1`) or in `autoexec.cfg`. Cheat codes are
typed in the chat line (`T`) during play, e.g. `god`.

- [`CONSOLE.md`](CONSOLE.md) lists the commands and cheat codes.
- [`VARIABLES.md`](VARIABLES.md) lists the settings.

## Where things are

| File | What |
|---|---|
| `autoexec.cfg` | Your settings and key bindings, rewritten when the game exits. `autoexec.cfg.retail` is the shipped one: copy it over yours to start from the defaults. |
| `display.cfg` | The display settings the launcher reads. |
| `Profiles/` | Your player profiles: key bindings and most options. |
| `Save/` | Saved games. |
| `launchcmds.txt` | The command line the launcher last started the game with. |
| `nolf2srv.log`, `BanList.txt` | The dedicated server's log (below), and the players banned from a server, written when one stops. |
| `SHA256SUMS` | The checksum of every file of the release (`sha256sum -c SHA256SUMS`). |
| `RETAIL.sha256` | The checksum of every file from your discs, after `--prepare` (`--verify`, or `sha256sum -c RETAIL.sha256`). |

## Multiplayer

Sierra's servers for the Internet server list are gone. The modern build
uses the list of 333networks (333networks.com), a community master server.
In the legacy build the list is empty. LAN games and joining a server by
its address work in both. You can join only the servers of your own build;
the version filter of the list hides the others. The modern build does not
play with retail 1.3 players and servers: the game code differs, which the
handshake checks.

## A dedicated server

The game directory also has the game's stand-alone server, `NOLF2Srv.exe`:
a server with no player of its own, which keeps hosting a game for others
to join over the LAN, from the Internet server list (modern build) or by
its address.

Its settings are a player profile's: the game type, missions, number of
players, port, password and options that the game's Multiplayer > Host
screens save in `Profiles/<name>.txt` (and the mission lists in the
`Profiles/<name>/` folder). Set them up there first.

- **From the game:** Multiplayer > Host, turn on "Dedicated server", and
  start: the game closes and the server starts with your profile.
- **Windows:** start `NOLF2Srv.exe`. With one profile it uses it; with
  several it asks which. `NOLF2Srv.exe -profile <name>` names it.
- **Linux:**

  ```sh
  ./linux-server.sh                      # the only profile, or it asks which
  ./linux-server.sh --profile Player -name "My server" -port 27888
  ```

  Without a display (a server machine, a container) it runs under
  `xvfb-run`, a virtual display, which then needs to be installed (`xvfb`),
  and the profile must be named when there are several.
  `./linux-server.sh --help` lists the options.

On the command line `-profile <name>` picks the profile, and `-name
<session name>` and `-port <port>` override its own. To set up a server on a
machine where the game is never played, copy a profile (`Profiles/<name>.txt`
and its folder) from one where it is.

The server's console is written to `nolf2srv.log` in the game directory,
emptied at each start. The modern build always writes it, with the time of
each line, and adds where it is hosted (address, UDP port, players, LAN
only or not) and any error that stops it; `+errorlog 0` turns it off. The
legacy build writes it only with `+errorlog 1` (`linux-server.sh` passes
that).

The server answers on UDP port 27888 (or the profile's port, or `-port`):
let it through the firewall for players on other machines. For the Internet
server list (modern build, and not a LAN-only game), also open the UDP port
above it (27889), and forward both ports in the router. It runs until
Stop Server is clicked, or the process is ended (Ctrl+C for
`linux-server.sh`).
