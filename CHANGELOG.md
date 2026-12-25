# Changelog

What the modern build changes from the retail game: _No One Lives Forever 2:
A Spy in H.A.R.M.'s Way_, version 1.3.

The release build is the retail game rebuilt from source, unchanged, bugs
included; none of this applies to it. [`docs/MODERN.md`](docs/MODERN.md)
covers each change in detail, under its item number (M-E1, M-G2 and so on).
[`docs/RETAIL_BUGS.md`](docs/RETAIL_BUGS.md) describes the retail bugs.

## Unreleased

- **Internet play through 333networks.** The Internet server list works
  again. Sierra's servers are gone; the modern build uses the community
  master server of 333networks (333networks.com). To host, open two UDP
  ports: 27888 and 27889. (M-E6)
- **The frame-rate counter can go in a corner.** Display > Show frame rate
  is Off, Left, Centre or Right (`ShowFramerate` 0 to 3; 1, the centre,
  as before). (M-G44, issue #9)
- **No settings in the registry.** The launcher, the game and the
  dedicated server keep their settings (the launcher's options, the last
  profile, the finished game's chapter list, the mod) in `launcher.ini`
  beside the program. Before, they were under the user's registry key,
  which a new Wine or Proton prefix loses. A value that the file does not
  have is read from that key, but the key is never written. (M-L7, M-G71)
- **"4:3 cinematics" is now `RestrictCinematicsTo4x3`**, the name nolfsrc
  uses. A config with only the old `Cinematics43` keeps its value. (M-G36)
- **The space suit's visor and the binoculars fill a wide screen.** On
  screens wider than 4:3 the world showed beside them, in play and in
  cutscenes. (M-G93)
- **The installers have `--prepare` and `--verify`, and there is one for
  the Mac.** Without disc images, copy the retail files from an installed
  game, then run the installer with `--prepare` and `--verify`
  (`docs/INSTALL.md`, "Manual install"). `--prepare` finds the retail game
  DLLs by name in each archive's directory. `--verify` checks the files
  from the discs against the new `RETAIL.sha256`. `SHA256SUMS` now lists
  only the files of the archive. `mac-install.command` needs only the
  Perl that macOS has.
- **The game starts with Proton's `PROTON_DXVK_D3D8=1`.** DXVK's Direct3D 8
  refused the game's window and it stopped with the "hardware TnL
  device" message. (M-E74)
- **A crafted player name or chat line can no longer crash you through the
  error log.** With `ErrorLog 1`, each console line was written to
  `error.log` as a format string. (M-E73)
- **Subtitles are centred on wide screens.** In play and in cut-scenes
  they sat left of the middle at any resolution wider than 4:3. (M-G2)
- **Installing needs only your two discs.** The data of Sierra's free
  English 1.3 update now comes with each release, as `nolf2src.rez`, so
  `nolf2-update_1x3.exe` is no longer needed. The archive is about 70 MB
  instead of a few. Unpack each release into a new, empty directory, as
  before: a directory set up by an older release still has
  `Update_v1x3.rez`, which the installer rejects as not this release's.
- **The launcher stays open while the game runs.** `NOLF2Launcher.exe`
  hides its window and waits for the game (or the dedicated server) to
  end, so Steam's overlay and Remote Play keep working when the game is
  started from the launcher. (M-L9)
- **The official map packs come with the game.** Sierra's two free
  multiplayer map packs -- nine deathmatch worlds (`DM_01` to `DM_09`) and
  seven Doomsday worlds (`DD_01` to `DD_07`) -- are in each release, as
  `MapPack001.rez` and `MapPack002.rez`, the archives their installers
  installed, so there is nothing else to install to host or join them.
- **`gimmemod`, `gimmegear` and `budonkadonk` work.** In the original
  game `gimmemod` gave gear, `gimmegear` did nothing (a single mod took
  the nonsense code `ewkkckmb`), and the third-person cheat worked only in
  multiplayer. (M-G92)
- **Menus can be clicked on Windows with display scaling above 100%.**
  The game now tells Windows it handles DPI itself; before, with scaling
  at 150% for example, the cursor moved but clicks missed in a borderless
  window at the desktop's resolution. (M-E71)
- **V-sync in a window no longer halves the frame rate** (Wine, Linux and
  Steam Deck). With V-sync on, a window or borderless full screen is now
  capped at the display's refresh rate instead of waiting for each
  refresh, so a demanding scene costs a few frames a second rather than
  half of them; the desktop already keeps a window from tearing. Full
  screen still waits for the refresh. (M-E70; issue #4)
- **No stripes down the sides of the scope and the camera's zoom.** The
  masks fell a little short of the screen's sides, in the original game
  too; the black now reaches them, on wide screens and at 4:3. (M-G90;
  issue #2)
- **`FrameTimeLog` shows the projected shadows' time** as a part of its
  own, `shadows`, and the shadows on High no longer throw a buffer away for
  every piece of the world they fall on. (M-E69)
- **Damage flashes fill widescreen views.** The health and armor hit
  flashes widen with the viewport while keeping their original height,
  fade and intensity. (M-G89)
- **V-sync off in a window under Wine:** explicitly requests immediate
  presentation, including borderless full screen, instead of leaving the
  interval at its default, which Wine can synchronize to the display even
  with an unlimited frame rate. (M-E62)
- **No more hitch every second without a controller.** The game looked
  for a controller in each of XInput's four slots once a second, in the
  middle of a frame, and on Windows asking about an empty slot can take
  milliseconds; it now looks from a thread of its own. A controller plugged
  in is still found within a second. (M-E59)
- **`FrameTimeLog`: what a slow frame was spent on.** `FrameTimeLog 20` in
  the console (or `+FrameTimeLog 20` on the command line) writes every
  frame of 20 ms or more to `frametime.log`, with its time split into
  input, server, game, drawing, present, sound and the rest, and a summary
  every ten seconds (`docs/CONSOLE.md`). (M-E58)
- **The launcher plays on Windows without an installer's registry.** It
  plays the game in its own folder and offers Play, never "Install"; its
  settings and the game's are kept for your Windows user, so no
  administrator is needed. (M-L6, M-L7, M-G71; issue #1)
- **A fresh install starts in a window that fits the desktop**, the
  largest of the desktop's shape (1600x900 on a 1920x1080 desktop), on
  Windows and Linux alike, instead of at the detail setting's 640x480 to
  1024x768; on a Steam Deck, full screen at its 1280x800. The launcher's
  Display dialog shows it; later runs keep what Options > Display or the
  launcher chose. (M-L8)
- **Windows, legacy build: `windows-install.bat` registers the game** as
  the original installer did, for the retail launcher. (issue #1)
- **The installers refuse a release copied over another installation.**
  Each public archive carries a `SHA256SUMS` of every file of the release
  and every file the installer writes; `linux-install.sh` and
  `windows-install.bat` check the directory against it first, and stop if
  a file is missing, changed or not part of the release (saves, profiles,
  settings, logs and screenshots are allowed). After an install,
  `sha256sum -c SHA256SUMS` checks every file.
- **One way to start the game on Linux: `linux-run.sh` opens the launcher**,
  `NOLF2.exe`, as the game starts on Windows. It replaces both the old
  `linux-run.sh`, which skipped the launcher, and `linux-run-launcher.sh`;
  its arguments go to the launcher, which passes them to the game. The
  modern build starts as Options > Display last left it (a fresh install in
  a window; `./linux-run.sh ++windowed 1` forces one), and needs nothing in
  the registry. The archives no longer carry a `nolf2cmds.txt`, which
  the launcher never reads.
- **Releases:** every tag `v*` makes a GitHub release with the modern
  build's archives, `nolf2src-<version>.tar.gz` and its debug build
  `nolf2src-debug-<version>.tar.gz`.
- **The dedicated server** (`NOLF2Srv.exe`) logs its console to
  `nolf2srv.log`, each line with its time, says where it is hosted (address,
  port, players, LAN only or not) and why it stopped, and starts without
  the installer's registry. `linux-server.sh` runs it on Linux, without a
  display too. Its console no longer loses or holds back what is printed
  while no world runs, or the error that stopped it, and counts unique
  players right.
  (M-G50, M-G72, M-G73, M-G74)
- **A developer console**, opened with backquote or Shift+Esc, with
  `GetPos` and `SetPos`. (M-E5)
- **Out of the water at high frame rates** the player floats and jumps as
  high as at 60 frames a second. (M-E4)
- **The frame-rate limit's default is 240** (it was 300). The Display
  screen's choices are unchanged, and multiplayer stays at 60. (M-E4)
- **Documentation** moves to `docs/`, with new
  [`docs/INSTALL.md`](docs/INSTALL.md), [`docs/CONSOLE.md`](docs/CONSOLE.md)
  and [`docs/VARIABLES.md`](docs/VARIABLES.md).
- **Multiplayer: what one machine can do to another.** A server with a
  password kicks a client that gives the wrong one, and no remote client
  plays before the join handshake (version, game files, password) is done;
  a player's name or chat line is never printed as a format, by the
  server's engine or by the client, and a long chat line no longer overruns
  the client's buffer, on a retail server too; the engine ignores a
  client's repeated hello and terminates the strings it reads from the
  network. (M-E40 to M-E43, M-G80, M-G81)
- **DirectInput no longer enumerates every device at startup**: only the
  keyboard and mouse are opened, as the controller is read through XInput.
  A Windows 11 startup crash was inside that enumeration. (M-E33)
- **Engine checks against crashes and corruption**: a model node one past
  the last, an animation whose keyframes all lie at time 0, a malformed
  world file (a polygon of more than 40 vertices, a texture name or node
  index out of range), an object DLL of the wrong version (freed twice) or
  with a bad property type, a nested message too large for its size field,
  and a string read from a message that left the rest of it out of step.
  Compressed vectors decode without their small loss. Saves and the network
  format are unchanged. (M-E45 to M-E54)
- **Retail bugs fixed:** a paused on-screen timer no longer counts down; a
  lip-sync line whose file names a bone the speaker's model lacks no longer
  moves the later bones with the wrong bone's motion; and with the camera
  on the player's head, an animation stepping back is moved on one frame,
  not ten. (M-G85, M-G86, M-G87)

## The modern build, compared with retail

### Graphics and display

- **Wide screens.** Every resolution at least as wide as 4:3 is offered,
  including wide ones, in the game and in the launcher. The field of view
  widens with the screen instead of stretching (Hor+), and the weapon's
  effects keep their shape. (M-E1, M-G1, M-E15)
- **A field-of-view slider** on the Display screen, 50 to 100 degrees
  vertical (78 in retail). (M-G4)
- **Menus and the HUD at any resolution.** On a wide screen the menus keep
  their 4:3 layout, centred, with their 3D art beside them, and the HUD keeps
  to the screen's edges. Retail stretched them, and at 16:9 the menus ran off
  the bottom of the screen. (M-G2)
- **Scopes and camera overlays** black out the sides of a wide screen
  instead of showing the world past them. (M-G34)
- **Cinematics** can be limited to 4:3 with side bars ("4:3 cinematics" on
  the Display screen). (M-G36)
- **Window mode:** full screen, a window, or a borderless window at the
  desktop's resolution, on the Display screen and in the launcher. A change
  applies at once. A window can be any size, a framed window keeps its whole
  picture, and the window opens on the primary monitor. (M-E2, M-G40, M-G42,
  M-E30, M-G70, M-L5)
- **Run in background:** in a window, the game no longer goes black and
  reloads when it loses the focus, and can play on behind other windows
  (Display screen). (M-G41)
- **No crash at 3840x2160**, and none leaving the Display screen when no
  resolution is listed. (M-E31)
- **Antialiasing** (2x, 4x or 8x), full screen or in a window, on the
  Display screen. (M-E13)
- **Anisotropic filtering** at 2x, 4x, 8x or 16x. Retail's "On" was no
  better than bilinear. (M-G45)
- **A frame-rate counter** (`ShowFramerate 1`). (M-G44)

### Frame rate and timing

- **A frame-rate limit.** Retail had none and ran as fast as it could. The
  limit is 240 frames a second by default; the Display screen offers 30 to
  300, or none; multiplayer stays at 60 at most. (M-E4)
- **The game behaves the same at high frame rates.** In retail, at high
  frame rates the AIs slowed down (a third of their speed at 300), the player
  walked slower and crouch-walked barely at all, snow and rain stopped
  falling, weapon inaccuracy, fire sparks and debris changed with the frame
  rate, and the player floated lower in water and jumped out of it lower.
  (M-E4)
- **The music** no longer drops out of its warning and combat themes above
  100 frames a second. (M-G30)

### Controls

- **Mouse look fixed.** Retail counted each mouse movement two to four
  times, unevenly, and more at high frame rates, which made aim jumpy and hard
  to control. Each movement now counts once. The sensitivity slider reaches
  lower for today's mice, and the "Input rate" slider, which no longer does
  anything for the mouse, is gone. (M-E3)
- **The mouse wheel** moves through the menus as the arrow keys do. (M-G43)
- **A developer console.** The key left of `1` (backquote) or Shift+Esc
  drops it down over the top of the screen, readable at any resolution:
  engine and game commands, variables and cheats, with their output, a
  history, Tab completion and scrolling. Single player pauses while it is
  down. New commands `GetPos` and `SetPos x y z` say where the player is
  and move them (single player). See [`docs/CONSOLE.md`](docs/CONSOLE.md).
  (M-E5)

### Controller

- **Xbox-style (XInput) controllers**, including the Steam Deck's controls
  through Steam Input. Buttons are rebindable like keys, and a controller can
  be plugged in at any time. (M-G47, M-E20)
- **Analog look and movement**: the right stick looks, the left stick walks
  or runs with how far it is pushed, and both drive the snowmobile. (M-G47)
- **A default layout** for the controller in every profile. (M-G60)
- **The menus, cut-scenes and dialogue choices** work with the controller:
  the d-pad or left stick, A, B and Start; A skips cut-scenes. (M-G61)
- **A Controller screen** with look speed, invert look and dead zones, in
  place of retail's joystick set-up. (M-G62)
- DirectInput joysticks are no longer used, and DirectInput no longer
  enumerates the machine's devices at startup. (M-E21, M-E33)

### Sound and movies

- **No proprietary middleware.** Bink is replaced by our own FFmpeg-based
  player; the intro movies play. (M-X1)

### Multiplayer

- **Internet play through 333networks.** The Internet server list works
  again. Sierra's servers are gone; the modern build uses the community
  master server of 333networks (333networks.com). To host, open two UDP
  ports: 27888 and 27889. (M-E6)
- **No CD key.** Sierra's key servers are gone, so retail could no longer
  join an Internet server, or any server by address. The key check and the
  key field are gone. (M-G17)
- **Names and chat** with `%` in them, and over-long chat lines, can no
  longer crash clients and servers. (M-G5)
- **The server ignores** debugging and single-player commands from remote
  clients and out-of-range skill levels, and keeps player names unique.
  (M-G7, M-G8, M-G9)
- **The server list** keeps the selected server. (M-G26)
- The modern build plays with other modern builds only: the multiplayer
  handshake turns away a client whose game code differs from the server's.

### Launcher and installation

- **The launcher in the game directory**, with a script to start it under
  Wine. (M-L1)
- **No disc.** The launcher no longer probes optical drives at every start.
  (M-L4)
- **The launcher's dedicated server** starts. Retail looked for a program
  under the wrong name. (M-L2)
- **Window mode** in the launcher's Display dialog. (M-L5)

### Bug fixes

These retail bugs are fixed (details in
[`docs/RETAIL_BUGS.md`](docs/RETAIL_BUGS.md)):

- **Ones you can see:**
  - The frame-rate faults above (M-E4, M-G30) and mouse look (M-E3).
  - Grass and snow volumes could crash the game as they came into or went
    out of view. (M-G19, M-G20)
  - The zoomed view was about 7% flatter than the normal one. (M-G35)
  - A controller's buttons were bound to the wrong controls. (M-G63)
  - An AI backing away faced the wrong way; a keyframed object that did not
    move lost its rotation; a client effect's colour step set the wrong
    colour. (M-G12, M-G13, M-G15)
- **Crashes:**
  - An object's activation link broken while in use. (M-G18)
  - An AI's forced dodge, and an AI checking a body that is gone. (M-G22,
    M-G23)
  - Head and aim tracking going wrong at an extreme angle. (M-G25)
  - A radar object without a type. (M-G27)
  - Facing a zero direction, and a music mood with no levels. (M-G10,
    M-G11, M-G14)
  - Missing checks in the engine's client interface, and its console
    print. (M-E8, M-E10)
  - An endless loop stopping music. (M-E7)
- **Security:**
  - Format strings and over-long lines in names and chat. (M-G5)
  - An unbounded server message; debugging messages obeyed from any
    client; skill levels out of range. (M-G6, M-G7, M-G8)
- **Leaks and smaller errors:**
  - the launcher's path buffer and find handles (M-L3);
  - a leaked file on a stream error (M-E12);
  - a string's length (M-G16);
  - error and trace messages naming the wrong function or parameter (M-E9,
    M-E11).

### Not included

- The damage flash on wide screens (M-G38), a jukebox (M-G46), controller
  rumble (M-G64) and on-screen button prompts (M-G65).
