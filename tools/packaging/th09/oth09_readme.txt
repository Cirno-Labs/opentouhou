opentouhou th09
===============

oth09 is an unofficial native port of 東方花映塚 ~ Phantasmagoria of
Flower View (Touhou 9) for Windows, Linux and macOS, faithful down to
its replays. It needs your own copy of the game data to run.


Differences from the original
-----------------------------

The program plays as the original game does, and your scores and
replays keep the format of the original. Beyond the original, it has:

- Native packages for Windows, Linux and macOS.
- Translations and mods through othpatch, which also keeps the game
  up to date.
- Smooth motion between the 60 Hz steps of the game on faster
  displays.
- Rebindable keys, gamepad and joystick buttons for both players.
- Sharp, smooth or integer scaling of the screen to any window size,
  and full screen with F11 or Alt+Enter.
- Screenshots in PNG or JPEG with F12 or Print Screen.
- Portable mode, and --user-dir to keep your files in another folder.
- The game data read from a zip of the game folder.
- Your own font files in place of the fonts that the game uses.
- Paths longer than 260 characters on Windows.
- A message box when the game cannot start, and a log of the last
  start.

Network matches use a protocol of their own over UDP in place of the
DirectPlay of the original, so both players need oth09.


Installing
----------

The program needs the files of version 1.50a of the game: th09.dat and
thbgm.dat. Update a copy of the CD with the official 1.50a patch
first. The program refuses to start with a th09.dat of another
version, or a thbgm.dat that is not th09's.

Put the files of the package into the folder of the original game,
beside th09.dat and thbgm.dat:

- Windows: oth09.exe and othpatch.exe
- Linux: oth09.AppImage and othpatch. If they do not start, make them
  executable.
- macOS: oth09.app and othpatch

Then start the program. The program never changes the original game
files. Keep othpatch beside the program, under its supplied name, so
that it can find and update the game.

In the commands below, use oth09.exe and othpatch.exe on Windows,
./oth09.AppImage and ./othpatch on Linux, or ./othpatch on macOS.

On macOS, the program has no developer signature, and macOS runs a
downloaded program from a temporary copy that cannot see the files
beside it. Before the first start, open Terminal in the folder of the
game and type:

    xattr -dr com.apple.quarantine oth09.app othpatch

To keep the program in a different folder, give it the folder of the
game when you start it:

    oth09 --data <folder of the game>

On macOS, the program inside oth09.app takes the arguments:

    oth09.app/Contents/MacOS/oth09 --data <folder of the game>

--data also takes a zip of the folder of the game, which the program
reads without unpacking it.

Without --data, a zip of the game beside the program also works: the
program finds the game in it. On Windows, dropping the game folder or
a zip on the program works like --data.

To see all arguments and the folders that the program uses, type:

    oth09 --help

The program draws text in MS Gothic, as the original does, when the
system has it, and in the bundled IPAGothic otherwise. To use
another font file, put it in the opentouhou/fonts/ folder of the game
folder: a font there replaces the font of the same name.

The package also includes oth09_readme.txt and oth09_licenses.txt.
Their names keep them separate from the original game's documents.


Your files
----------

The program keeps your files in your user folder:

- config.ini, the settings
- score.dat, the scores
- replay/, the replays
- screenshots/
- oth09.log, the log of the last start. Send it with a bug report.

The user folder is:

- Windows: %APPDATA%\opentouhou\th09\
- Linux: ~/.local/share/opentouhou/th09/
- macOS: ~/Library/Application Support/opentouhou/th09/

On Linux, $XDG_DATA_HOME replaces ~/.local/share when it is set.

The files have the format of the original game. To keep your scores and
replays from the original game, copy its score.dat and replay/ folder
into the user folder.

To use a different user folder, start the program with:

    oth09 --user-dir <folder>

--user-dir moves only the user folder. The patches folder stays where
it is, so all games of one installation share it.


Portable mode
-------------

Put an empty file with the name portable.txt beside the program. The
program then keeps your files in the userdata/ folder beside it, and
reads patches from the patches/ folder beside it. Use this mode to keep
the game and your files together, for example on a USB drive.


Keys
----

- Arrow keys or keypad 2, 4, 6 and 8: move or select a menu item.
- Z: shoot or confirm. Hold it to charge, and release it for a charged
  attack. Return also confirms a menu choice.
- X: use a bomb or go back in a menu.
- Shift: move slowly while held.
- Escape: pause or open the menu.
- Ctrl: skip dialogue while held.
- F3: switch between sharp, smooth and integer scaling.
- F4: turn the smoothing between frames on or off.
- F11 or Alt+Enter: switch between window and full screen.
- F12 or Print Screen: save a screenshot.

With the charge setting of a side, Shift charges in place of Z, and Z
held for 8 frames also moves slowly.

On a gamepad, the directional pad or left stick moves, south shoots,
east bombs, west focuses, start opens the menu and north skips. The
keyboard keys above belong to Player 1. Player 2 plays on a gamepad or
joystick, or on keys bound for Player 2. Controllers go to the players
in the order they connect.

Change Player 1's bindings in the [input.keyboard], [input.gamepad]
and [input.joystick] sections of config.ini, and Player 2's in
[input.p2.keyboard], [input.p2.gamepad] and [input.p2.joystick].
Player 2's keyboard bindings are empty by default. The key config of
the options changes the gamepad and joystick buttons of each side. Its
device choice does not decide which devices a side reads: the bindings
do.


Playing
-------

Two characters play side by side, each on a field of its own. Enemies
and bullets that a side destroys send attacks to the other field, as
do its charged attacks. A side that loses all its lives loses the
round.

There are 16 characters: Reimu, Marisa, Sakuya, Youmu, Reisen, Cirno,
Lyrica, Mystia, Tewi, Yuuka, Aya, Medicine, Komachi, Eiki, Merlin and
Lunasa.

- Story: Player 1 plays nine rounds against characters that the CPU
  plays, with dialogue between them, to the ending of the character.
  After a lost round, the continue menu offers to play the round
  again.
- Extra Start: the Extra story, which opens once all twelve characters
  from Reimu to Medicine have cleared the story.
- Match: Player 1 against Player 2, a player against the CPU, the CPU
  on both sides, or Player 1 against Player 2 over the network, on a
  chosen difficulty, characters and stage.

A game starts with Reimu, Marisa, Sakuya, Youmu and Reisen. Clears of
the story open more characters among those that the story has met:
Cirno and Mystia after two of the first five clear, Lyrica and Tewi
after four of the first nine, and Yuuka, Aya and Medicine after all
nine. All twelve clears open Komachi in the Extra story. A clear with
Komachi opens Eiki there, and a clear with Eiki opens every character
in the story and the Extra story, and Merlin and Lunasa in Match.

After a game, the program offers to save its replay in the replay/
folder of the user folder, as th9_01.rpy to th9_25.rpy. The replay
menu of the title plays these, and up to 25 more named
th9_udXXXX.rpy, as the original game does. Result shows the high
scores, and Music Room the music heard so far.


Network matches
---------------

Choose the network entry of Match on both computers. One program hosts
and the other joins. The [netplay] section of config.ini holds the
setup, in place of the IP.txt of the original:

- host: the name or address of the host to join. Leave it empty to
  host.
- port: the UDP port, 10800 by default. The host must accept UDP on
  it.
- sync: lan, high, low (the default) or bad, from the fastest link to
  the worst. A slower setting delays each input by more frames. The
  host's setting applies.
- side: 1p, 2p or auto (the default). The host's choice applies, and
  auto hosts as Player 1.

To override the section for one run, start the program with --host, or
with --join <host[:port]>. A match ends when no packet arrives for ten
seconds. The browser version has no network matches.


Settings
--------

config.ini in the user folder holds the settings: the video, screenshot
and key settings, and the options of the game. The options menu
changes most of the [game] settings.

- [game] show_fps: shows the frame rate. It is enabled by default. Set
  it to false to hide the counter.
- [game] music: off, wave (the default) or midi (see MIDI music).
- [game] color: 32 (the default) or 16, the color depth of the
  screen. It applies in a window too, not only in full screen as in
  the original.
- [game] sound, bgm_volume and se_volume: the sound effects on or off,
  and the volumes of music and sound effects in percent.
- [game] lives: 0 to 2, 0 by default. A continue of the story gives
  this many lives and two more.
- [game] p1_charge and p2_charge: slow (the default) or charge, what
  Shift does for each side.
- [video] fullscreen: starts the program in full screen. It is false by
  default. F11 and Alt+Enter change it.
- [video] interpolation: smooths motion between the 60 Hz steps of the
  game on faster displays. It is on by default. Set it to false to show
  each step as the game drew it. F4 turns it on or off.
- [video] scaling: sharp, smooth or integer. sharp (the default) shows
  square pixels as large as the window allows, smooth scales with soft
  edges, and integer shows square pixels at a whole multiple of 640x480,
  with a black border around them. F3 steps through the three.
- [screenshot] resolution: native (the default) or window. format: png
  (the default) or jpg. jpeg_quality: 1 to 100, 90 by default.
- [patches] enabled: set it to false to turn off all patches.
  disabled: the names of patches to leave out, separated by commas.
  language: the code of the language pack to use, as othpatch --list
  shows it, or ja for the original game without a translation.


MIDI music
----------

With music = midi, the program plays the original's MIDI songs, the .mid
files of the game. A mod's midi/<name>.mid plays in place of the song of
the same name, whatever its extension. Version 1.50a lacks some of the
.mid files, and those songs play silence, as in the original.

Turn it on with music = midi under [game] in config.ini. The options
menu offers only off and wave. The [midi] section chooses the synth:

- [midi] synth: soundfont (the default), sc88, sc88pro or system.
- [midi] soundfont: the path of an SF2 file. Empty (the default) plays
  GeneralUser GS from the gugs patch, which othpatch gugs installs.
- [midi] roms: the folder that holds your own SC-88 or SC-88Pro ROMs,
  for sc88 and sc88pro.
- [midi] port: the system MIDI out port, for system. Empty (the default)
  picks the first port.

A synth that fails to open logs a warning in oth09.log, and the game
plays its recorded music instead. The ROMs and the SoundFont do not ship
with the game.


Translations and updates
------------------------

The program applies the patches in the patches folder:

- Windows: %APPDATA%\opentouhou\patches\
- Linux: ~/.local/share/opentouhou/patches/
- macOS: ~/Library/Application Support/opentouhou/patches/
- Portable mode: patches/ beside the program

The patches folder holds one folder per patch, as othpatch installs
them. The program uses one language pack and every other patch that no
patch needs, each with the patches that it needs. The language is
[patches] language. Without it, the program uses the only
language pack, or of several, the one for the language of your system.
oth09.log tells which patches apply and why.

Keep othpatch beside the game, under its supplied name. It downloads
translations from patches.opentouhou.org and updates your installed
patches. Restart the game to use changed patches.

On the first run it selects your system language. Later runs keep your
selection and update your patches:

    othpatch

Choose another language, or return to the original Japanese:

    othpatch <code>
    othpatch ja

This sets [patches] language in config.ini; other language packs stay
installed. With a custom --user-dir, set language = <code> under
[patches] in that config.ini yourself.

List the languages and mods available for the game, and the installed
mods:

    othpatch --list

Install a mod by its name, or remove it:

    othpatch <name>
    othpatch --remove <name>

Installation gets the required dependencies; removal also removes
dependencies that only that mod needs. If another patch needs the mod,
remove that patch first.

Each normal run also checks for newer releases of the games beside it
and of othpatch, and asks before installing them. To accept available
updates without a question:

    othpatch --update

Development builds are never replaced by release updates. Updates keep
your settings, scores and replays. A game's bundled othpatch replaces
the installed release only when it is newer.

For folder and patch details, or all arguments:

    othpatch --verbose
    othpatch --help

othpatch --dir <folder> selects a custom patches folder. It does not
change the game's patches folder; both must use the same location.


Credits
-------

- ZUN (Team Shanghai Alice): the original game, characters, art and music.
- Cirno Labs: the matching decompilation of the original game on which
  this port is based.
  https://github.com/Cirno-Labs/th09
- thpatch.net community: the translations that othpatch downloads.
- SDL, SDL_ttf, FreeType, HarfBuzz, FFmpeg, libjpeg-turbo, zlib, curl
  and Mbed TLS: libraries.
- IPAGothic and IPAPGothic: the bundled fonts, IPA fonts by the IPA.
- MAME: the SC-88 and SC-88Pro emulation is ported from MAME.
  https://github.com/mamedev/mame

Source and documentation:
https://github.com/Cirno-Labs/opentouhou
Full licensing details available in oth09_licenses.txt.

This is an unofficial port, not endorsed by ZUN.
