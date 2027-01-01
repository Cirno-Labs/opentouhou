opentouhou th08
===============

oth08 is an unofficial native port of 東方永夜抄 ~ Imperishable Night
(Touhou 8) for Windows, Linux and macOS, faithful down to its replays.
It needs your own copy of the game data to run.


Differences from the original
-----------------------------

The program plays as the original game does, and your scores and
replays keep the format of the original. Beyond the original, it has:

- Native packages for Windows, Linux and macOS.
- Translations and mods through othpatch, which also keeps the game
  up to date.
- Smooth motion between the 60 Hz steps of the game on faster
  displays.
- Rebindable keys, gamepad and joystick buttons.
- Sharp, smooth or integer scaling of the screen to any window size,
  and full screen with F11 or Alt+Enter.
- Screenshots in PNG or JPEG with F12 or Print Screen.
- Portable mode, and --user-dir to keep your files in another folder.
- The game data read from a zip of the game folder.
- Your own font files in place of the fonts that the game uses.
- Paths longer than 260 characters on Windows.
- A message box when the game cannot start, and a log of the last
  start.


Installing
----------

The program needs the files of version 1.00d of the game: th08.dat and
thbgm.dat. Update a copy of 1.00b with the official 1.00d patch
first. The program refuses to start with a th08.dat of another
version, or a thbgm.dat that is not th08's.

Put the files of the package into the folder of the original game,
beside th08.dat and thbgm.dat:

- Windows: oth08.exe and othpatch.exe
- Linux: oth08.AppImage and othpatch. If they do not start, make them
  executable.
- macOS: oth08.app and othpatch

Then start the program. The program never changes the original game
files. Keep othpatch beside the program, under its supplied name, so
that it can find and update the game.

In the commands below, use oth08.exe and othpatch.exe on Windows,
./oth08.AppImage and ./othpatch on Linux, or ./othpatch on macOS.

On macOS, the program has no developer signature, and macOS runs a
downloaded program from a temporary copy that cannot see the files
beside it. Before the first start, open Terminal in the folder of the
game and type:

    xattr -dr com.apple.quarantine oth08.app othpatch

To keep the program in a different folder, give it the folder of the
game when you start it:

    oth08 --data <folder of the game>

On macOS, the program inside oth08.app takes the arguments:

    oth08.app/Contents/MacOS/oth08 --data <folder of the game>

--data also takes a zip of the folder of the game, which the program
reads without unpacking it.

Without --data, a zip of the game beside the program also works: the
program finds the game in it. On Windows, dropping the game folder or
a zip on the program works like --data.

To see all arguments and the folders that the program uses, type:

    oth08 --help

The program draws text in MS Gothic, as the original does, when the
system has it, and in the bundled IPAGothic otherwise. To use
another font file, put it in the opentouhou/fonts/ folder of the game
folder: a font there replaces the font of the same name.

The package also includes oth08_readme.txt and oth08_licenses.txt.
Their names keep them separate from the original game's documents.


Your files
----------

The program keeps your files in your user folder:

- config.ini, the settings
- score.dat, the scores
- replay/, the replays
- screenshots/
- oth08.log, the log of the last start. Send it with a bug report.

The user folder is:

- Windows: %APPDATA%\opentouhou\th08\
- Linux: ~/.local/share/opentouhou/th08/
- macOS: ~/Library/Application Support/opentouhou/th08/

On Linux, $XDG_DATA_HOME replaces ~/.local/share when it is set.

The files have the format of the original game. To keep your scores and
replays from the original game, copy its score.dat and replay/ folder
into the user folder.

To use a different user folder, start the program with:

    oth08 --user-dir <folder>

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
- Z: shoot or confirm. Return also confirms a menu choice.
- X: use a bomb or go back in a menu.
- Shift: move slowly while held. Held for 7 frames, it also puts the
  youkai of a team in front, and released for 7 frames, the human.
- Escape: pause or open the menu.
- Ctrl: skip dialogue while held.
- F3: switch between sharp, smooth and integer scaling.
- F4: turn the smoothing between frames on or off.
- F11 or Alt+Enter: switch between window and full screen.
- F12 or Print Screen: save a screenshot.

On a gamepad, the directional pad or left stick moves, south shoots,
east bombs, west focuses, start opens the menu and north skips. Change
bindings in the [input.keyboard], [input.gamepad] and [input.joystick]
sections of config.ini.


Playing
-------

A game is played by one of four teams, each of a human and a youkai:
Reimu and Yukari, Marisa and Alice, Sakuya and Remilia, or Youmu and
Yuyuko. The character in front picks the shot, the options and the
bomb. Stage 4 is 4A or 4B, by the shot.

The night clock advances as the stages pass: a step for each of the
stages 1 to 5, or two when a stage ends with fewer time orbs than its
quota, and a step for each continue. From the eleventh step on, a game
over ends the game, and when the night runs out, the game goes on to
an ending.

Stage 6A leads to Final A, and stage 6B to Final B. Once a team has
cleared Final A, a run of that team without continues, or of a
character alone, can choose stage 6B in the dialogue after stage 5.

- Extra: a team that has cleared Final B without continues, on Easy,
  Normal, Hard or Lunatic, can play the Extra stage. Once every team
  can, the eight characters can also play alone, Extra included.
- Practice: a shot can practise each stage it has reached on the
  difficulty, and both stage 4s once it has reached stage 6B.
- Spell Practice opens once any team has cleared Final A. It offers
  each spell card that any shot has met in a game or in practice.
- Last Words are spell cards that only Spell Practice offers. Each
  opens on a goal of its own, such as clearing Final B without
  continues with more shots, capturing more cards in Spell Practice,
  or capturing or meeting given cards. A Last Word plays on its stage
  on Normal.

After a game, a practice or a Spell Practice, the program offers to
save its replay in the replay/ folder of the user folder, as
th8_01.rpy to th8_15.rpy. The replay menu of the title plays these,
and up to 45 more named th8_udXXXX.rpy, as the original game does.


Settings
--------

config.ini in the user folder holds the settings: the video, screenshot
and key settings, and the options of the game.

- [game] show_fps: shows the frame rate outside ending scenes. It is
  enabled by default. Set it to false to hide the counter.
- [game] shoot_focuses: shoot held on a gamepad or joystick for 10
  frames also focuses. It is on by default. Set it to false to focus
  only with the focus button.
- [game] slowdown: slows the game down where many bullets show. A game
  in this mode saves no score and no replay. It is off by default. The
  options menu also changes it.
- [game] effects_quality: 0 to 2, 2 by default. Below 2, the falling
  petals do not draw.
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
the same name, whatever its extension.

Turn it on with music = midi under [game] in config.ini, or in the
options menu. The [midi] section chooses the synth:

- [midi] synth: soundfont (the default), sc88, sc88pro or system.
- [midi] soundfont: the path of an SF2 file. Empty (the default) plays
  GeneralUser GS from the gugs patch, which othpatch gugs installs.
- [midi] roms: the folder that holds your own SC-88 or SC-88Pro ROMs,
  for sc88 and sc88pro.
- [midi] port: the system MIDI out port, for system. Empty (the default)
  picks the first port.

A synth that fails to open logs a warning in oth08.log, and the game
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
oth08.log tells which patches apply and why.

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
  https://github.com/Cirno-Labs/th08
- thpatch.net community: the translations that othpatch downloads.
- SDL, SDL_ttf, FreeType, HarfBuzz, FFmpeg, libjpeg-turbo, zlib, curl
  and Mbed TLS: libraries.
- IPAGothic and IPAPGothic: the bundled fonts, IPA fonts by the IPA.
- MAME: the SC-88 and SC-88Pro emulation is ported from MAME.
  https://github.com/mamedev/mame

Source and documentation:
https://github.com/Cirno-Labs/opentouhou
Full licensing details available in oth08_licenses.txt.

This is an unofficial port, not endorsed by ZUN.
