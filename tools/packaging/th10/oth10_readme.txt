opentouhou th10
===============

oth10 is an unofficial native port of 東方風神録 ~ Mountain of Faith
(Touhou 10) for Windows, Linux and macOS, faithful down to its
replays. It needs your own copy of the game data to run.


Differences from the original
-----------------------------

The program plays as the original game does, and your scores and
replays keep the format of the original. Beyond the original, it has:

- Native packages for Windows, Linux and macOS.
- English and other languages from thpatch.net, and mods, through
  othpatch, which also keeps the game up to date.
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

The program has no MIDI output: the MIDI music setting plays the
recorded music, as the default setting does.


Installing
----------

The program needs the files of version 1.00a of the game: th10.dat
and thbgm.dat. Update a copy of the CD with the official 1.00a patch
first. The program refuses to start with a th10.dat of another
version.

Put the files of the package into the folder of the original game,
beside th10.dat and thbgm.dat:

- Windows: oth10.exe and othpatch.exe
- Linux: oth10.AppImage and othpatch. If they do not start, make them
  executable.
- macOS: oth10.app and othpatch

Then start the program. The program never changes the original game
files. Keep othpatch beside the program, under its supplied name, so
that it can find and update the game.

In the commands below, use oth10.exe and othpatch.exe on Windows,
./oth10.AppImage and ./othpatch on Linux, or ./othpatch on macOS.

On macOS, the program has no developer signature, and macOS runs a
downloaded program from a temporary copy that cannot see the files
beside it. Before the first start, open Terminal in the folder of the
game and type:

    xattr -dr com.apple.quarantine oth10.app othpatch

To keep the program in a different folder, give it the folder of the
game when you start it:

    oth10 --data <folder of the game>

On macOS, the program inside oth10.app takes the arguments:

    oth10.app/Contents/MacOS/oth10 --data <folder of the game>

--data also takes a zip of the folder of the game, which the program
reads without unpacking it.

Without --data, a zip of the game beside the program also works: the
program finds the game in it. On Windows, dropping the game folder or
a zip on the program works like --data.

To see all arguments and the folders that the program uses, type:

    oth10 --help

The program draws text in MS Gothic, as the original does, when the
system has it, and in the bundled IPAGothic otherwise. To use
another font file, put it in the opentouhou/fonts/ folder of the game
folder: a font there replaces the font of the same name.

The package also includes oth10_readme.txt and oth10_licenses.txt.
Their names keep them separate from the original game's documents.


Your files
----------

The program keeps your files in your user folder:

- config.ini, the settings
- scoreth10.dat, the scores, the spell card record and what is open
- replay/, the replays
- screenshots/
- oth10.log, the log of the last start. Send it with a bug report.

The user folder is:

- Windows: %APPDATA%\opentouhou\th10\
- Linux: ~/.local/share/opentouhou/th10/
- macOS: ~/Library/Application Support/opentouhou/th10/

On Linux, $XDG_DATA_HOME replaces ~/.local/share when it is set.

The files have the format of the original game. To keep your scores and
replays from the original game, copy its scoreth10.dat and replay/
folder into the user folder.

To use a different user folder, start the program with:

    oth10 --user-dir <folder>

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
- Shift: move slowly while held.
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

A game is played by Reimu or Marisa, each with three shot types, A, B
and C, on Easy, Normal, Hard or Lunatic.

- Start: the six stages of the story, to the ending of the shot. A
  clear without continues on Normal or above shows its good ending,
  any other clear its bad one.
- Extra Start: the Extra stage, which opens once any shot has seen its
  good ending. It offers the shots that have seen theirs.
- Practice Start: a single stage. A shot can practise each stage that
  it has cleared on the difficulty.
- Player Data: the high scores of each shot and difficulty, the spell
  cards met so far, and the captures and attempts of each shot.

At the end of a game, the program offers to save its replay in the
replay/ folder of the user folder, as th10_01.rpy to th10_25.rpy. The
replay menu of the title plays these. Music Room plays the music heard
so far.


Settings
--------

config.ini in the user folder holds the settings: the video, screenshot
and key settings, and the options of the game. The options menu
changes most of the [game] settings.

- [game] show_fps: shows the frame rate outside the ending. It is
  enabled by default. Set it to false to hide the counter.
- [game] music: off, wave (the default) or midi. midi plays the
  recorded music, as wave does.
- [game] color: 32 (the default) or 16, the color depth of the
  screen. It applies in a window too, not only in full screen as in
  the original.
- [game] sound, bgm_volume and se_volume: the sound effects on or off,
  and the volumes of music and sound effects in percent.
- [game] hints: off (the default), on or record, the hints of the
  options menu. With hints on, the game shows the stage tips of
  hint/hint_auto.txt and hint/hint_user.txt in the game folder, when
  they exist.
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
  disabled: patch ids to leave out, separated by commas, for example
  thpatch/lang_de. language: the code of the language pack to use, for
  example de, or ja for the original game without a translation.


Translations and updates
------------------------

The program applies the thcrap patches in the patches folder:

- Windows: %APPDATA%\opentouhou\patches\
- Linux: ~/.local/share/opentouhou/patches/
- macOS: ~/Library/Application Support/opentouhou/patches/
- Portable mode: patches/ beside the program

The patches folder has the layout of the repos/ folder of thcrap, so a
copy of that folder works: one folder per repository, and in it one
folder per patch. The program uses one language pack and every other
patch that no patch needs, each with the patches that it needs. The
language is [patches] language. Without it, the program uses the only
language pack, or of several, the one for the language of your system.
oth10.log tells which patches apply and why.

Keep othpatch beside the game, under its supplied name. It downloads
thpatch.net translations and updates your installed patches. Restart
the game to use changed patches.

On the first run it selects your system language. Later runs keep your
selection and update your patches:

    othpatch

Choose another language, or return to the original Japanese:

    othpatch en
    othpatch ja

This sets [patches] language in config.ini; other language packs stay
installed. With a custom --user-dir, set language = <code> under
[patches] in that config.ini yourself.

List available languages and installed mods:

    othpatch --list

Install a mod by repository and patch id, or remove it:

    othpatch nmlgc/aero
    othpatch --remove nmlgc/aero

A bare patch id works if only one repository has it. Installation gets
the required dependencies; removal also removes dependencies that only
that mod needs. If another patch needs the mod, remove that patch first.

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
- levzzz: the decompilation of the original game on which this port
  is based.
  https://github.com/levzzz5154/th10-decomp
- thpatch.net community: translations in the patch format of thcrap.
- SDL, SDL_ttf, FreeType, HarfBuzz, FFmpeg, libjpeg-turbo, zlib, curl
  and Mbed TLS: libraries.
- IPAGothic and IPAPGothic: the bundled fonts, IPA fonts by the IPA.

Source and documentation:
https://github.com/Cirno-Labs/opentouhou
Full licensing details available in oth10_licenses.txt.

This is an unofficial port, not endorsed by ZUN.
