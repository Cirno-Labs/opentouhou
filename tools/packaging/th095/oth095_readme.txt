opentouhou th095
================

oth095 is an unofficial native port of 東方文花帖 ~ Shoot the Bullet
(Touhou 9.5) for Windows, Linux and macOS, faithful down to its
replays. It needs your own copy of the game data to run.


Differences from the original
-----------------------------

The program plays as the original game does, and your scores, best
shots and replays keep the format of the original. Beyond the
original, it has:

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

The program has no MIDI output: the MIDI music setting plays the
recorded music, as the default setting does.


Installing
----------

The program needs the files of version 1.02a of the game: th095.dat
and thbgm.dat. Update a copy of the CD with the official 1.02a patch
first. The program refuses to start with a th095.dat of another
version.

Put the files of the package into the folder of the original game,
beside th095.dat and thbgm.dat:

- Windows: oth095.exe and othpatch.exe
- Linux: oth095.AppImage and othpatch. If they do not start, make them
  executable.
- macOS: oth095.app and othpatch

Then start the program. The program never changes the original game
files. Keep othpatch beside the program, under its supplied name, so
that it can find and update the game.

In the commands below, use oth095.exe and othpatch.exe on Windows,
./oth095.AppImage and ./othpatch on Linux, or ./othpatch on macOS.

On macOS, the program has no developer signature, and macOS runs a
downloaded program from a temporary copy that cannot see the files
beside it. Before the first start, open Terminal in the folder of the
game and type:

    xattr -dr com.apple.quarantine oth095.app othpatch

To keep the program in a different folder, give it the folder of the
game when you start it:

    oth095 --data <folder of the game>

On macOS, the program inside oth095.app takes the arguments:

    oth095.app/Contents/MacOS/oth095 --data <folder of the game>

--data also takes a zip of the folder of the game, which the program
reads without unpacking it.

Without --data, a zip of the game beside the program also works: the
program finds the game in it. On Windows, dropping the game folder or
a zip on the program works like --data.

To see all arguments and the folders that the program uses, type:

    oth095 --help

The program draws text in MS Gothic, as the original does, when the
system has it, and in the bundled IPAGothic otherwise. To use
another font file, put it in the opentouhou/fonts/ folder of the game
folder: a font there replaces the font of the same name.

The package also includes oth095_readme.txt and oth095_licenses.txt.
Their names keep them separate from the original game's documents.


Your files
----------

The program keeps your files in your user folder:

- config.ini, the settings
- scoreth095.dat, the scores, the records of each scene and what is
  open
- bestshot/, the best shot of each scene
- replay/, the replays
- screenshots/
- oth095.log, the log of the last start. Send it with a bug report.

The user folder is:

- Windows: %APPDATA%\opentouhou\th095\
- Linux: ~/.local/share/opentouhou/th095/
- macOS: ~/Library/Application Support/opentouhou/th095/

On Linux, $XDG_DATA_HOME replaces ~/.local/share when it is set.

The files have the format of the original game. To keep your scores,
best shots and replays from the original game, copy its
scoreth095.dat and its bestshot/ and replay/ folders into the user
folder.

To use a different user folder, start the program with:

    oth095 --user-dir <folder>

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

- Arrow keys or keypad 2, 4, 6 and 8: move Aya, aim the camera or
  select a menu item.
- Z: take a photo or confirm. Return also confirms a menu choice.
- X or Shift: move slowly while held, or go back in a menu.
- Escape: pause or open the menu.
- S: on the scene select, show or hide the slow rate of the best
  shot. On the result screen, keep the photo shown as the scene's best
  shot.
- L: on the scene select, lock or unlock the best shot of the scene.
- Ctrl: on the scene select, hide the details of the scene while
  held.
- F3: switch between sharp, smooth and integer scaling.
- F4: turn the smoothing between frames on or off.
- F11 or Alt+Enter: switch between window and full screen.
- F12 or Print Screen: save a screenshot.

On a gamepad, the directional pad or left stick moves, south takes a
photo, east moves slowly and start opens the menu. The options menu
changes the pad's buttons for photo, slow movement and the menu.
Change other bindings in the [input.keyboard], [input.gamepad] and
[input.joystick] sections of config.ini.


Playing
-------

Aya Shameimaru photographs the attacks of the youkai she meets. The
game has no stages, difficulties or characters to pick: it is ten
levels of scenes, then Extra and 号外 (level 12). Each scene is one
attack, with a time limit and a number of photos to take. A scene is
cleared once those photos are taken, and failed when Aya is hit or
the time runs out.

The camera charges by itself, and its viewfinder follows Aya toward
the youkai. The charge shows in percent. At full charge, hold Z: the
game slows down, the arrow keys move the viewfinder instead of Aya,
and the charge drains. Let go of Z to take the photo; if the charge
runs out first, the photo is lost. Holding Z and X together below full
charge charges faster. A photo clears the bullets in its frame.

A photo counts toward the scene only with the youkai in its frame;
the viewfinder turns red while it holds them. Its score grows with
the bullets and enemies in the frame, with the youkai near its middle
and with the bullets close to Aya. The scene's score adds up the
scores of its photos.

The menus of the title:

- Game Start: the scene select. Left and right turn the levels, up and
  down choose a scene. Each scene shows its mission, its high score and
  the photos taken in it. It also shows the scene's best shot, marked
  L when it is locked.
- Replay: plays a saved replay.
- Music Room: plays the music of the game, with its comments.
- Option: the pad's buttons, window or full screen, and the volumes of
  music and sound effects.
- Manual: the pages of the game's manual.
- Quit.

Level 1 is open from the start. Each further level, Extra included,
opens once enough scenes are cleared, in all levels or in the level
before it, or after 10,000 photos in the level before it. Extra needs
66 cleared scenes. 号外 shows locked once Extra is open, and opens
after 10,000 photos in Extra.

After the last photo of a scene, the result screen shows its photos.
Left and right turn them, and S keeps the photo shown as the scene's
best shot. A better photo replaces the best shot by itself, unless the
best shot is locked. The result screen offers retry, next scene,
return and save replay; the failed menu offers retry, quit and save
replay.

Save replay keeps the replay of the scene in the replay/ folder of
the user folder, as th95_01.rpy to th95_20.rpy. The replay menu of the
title plays these, and after them the replays named th95_ud????.rpy
in that folder.


Settings
--------

config.ini in the user folder holds the settings: the video, screenshot
and key settings, and the options of the game. The options menu
changes the volumes and full screen.

- [game] music: off, wave (the default) or midi. midi plays the
  recorded music, as wave does.
- [game] sound: the sound effects on (the default) or off.
- [game] bgm_volume and se_volume: the volumes of music and sound
  effects in percent, 100 and 80 by default.
- [game] show_fps and color change nothing in this game: the frame
  rate always shows, and the screen always has the colors of 32-bit
  mode.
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
oth095.log tells which patches apply and why.

Keep othpatch beside the game, under its supplied name. It downloads
translations from patches.opentouhou.org and updates your installed
patches. Restart the game to use changed patches.

On the first run it selects your system language. Later runs keep your
selection and update your patches:

    othpatch

Choose another language, such as English, or return to the original
Japanese:

    othpatch en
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
- N0zoM1z0: the decompilation of the original game on which this port
  is based.
  https://github.com/N0zoM1z0/th095
- thpatch.net community: the translations that othpatch downloads.
- SDL, SDL_ttf, FreeType, HarfBuzz, FFmpeg, libjpeg-turbo, zlib, curl
  and Mbed TLS: libraries.
- IPAGothic and IPAPGothic: the bundled fonts, IPA fonts by the IPA.

Source and documentation:
https://github.com/Cirno-Labs/opentouhou
Full licensing details available in oth095_licenses.txt.

This is an unofficial port, not endorsed by ZUN.
