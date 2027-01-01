# th07 changelog

## Unreleased

- Added the original's MIDI music, played through a SoundFont, the
  player's own SC-88 or SC-88Pro ROMs, or a system MIDI port.
- Fixed Border of Life, which did not start at Yuyuko's last spell
  card, Resurrection Butterfly.
- Fixed "%%" in English dialogue, endings, the music room and menu
  texts, which showed both percent signs.

## 1.4.0 (2026-12-28)

- Added reading the data from a zip beside the program.
- Added dropping the data on the program.
- Changed the choice of language by the system language to include a
  language pack that another pack needs, such as English under German.
- Changed the packages to ship othpatch 1.2.0.
- Fixed the ending pictures that fade in from white, which showed
  plain white and then the whole picture at once.
- Fixed bold text in the Thai and Traditional Chinese translations,
  which was wider than the original's.

## 1.3.0 (2026-12-27)

- Changed the patches to the ones that othpatch installs from
  https://patches.opentouhou.org/. The game no longer reads thcrap
  patches.
- Changed the packages to ship othpatch 1.1.0.
- Fixed Japanese letters whose shapes differed slightly from the
  original's.

## 1.2.0 (2026-12-22)

- Added F3 to switch between sharp, smooth and integer scaling.
- Added F4 to turn the smoothing between frames on or off.
- Added `--tick-rate` to run the game slowly, to see the smoothing.
- Added the one-frame loading screen when a game starts or restarts,
  and when going back to the title.
- Changed the sound effects to free all at once on quit, which is
  faster.
- Changed the replay menu's undefined slowdown to read `-nan%`, where
  the original shows a garbled `-1.#IO%`.
- Improved the smoothing at high refresh rates of:
  - fading sprites;
  - scrolling textures, such as the stage backgrounds;
  - the enemies' trails;
  - the boss's health bar;
  - the dialogue box as it opens;
  - the power gauge;
  - the spell card bonus and counts;
  - 3D sprites that turn, which also shrank between frames.
- Fixed thin lines at the edges of sprites in a window larger than
  640x480:
  - colored lines with smooth scaling, such as under the logo;
  - lines between the tiles of the stage backgrounds.
- Fixed the smoothing at high refresh rates sliding the camera in from
  the previous screen.
- Fixed text that differed slightly from the original's:
  - soft letter edges, such as in spell card names;
  - thin and dim strokes of bold text;
  - dim bottom row of letters such as y;
  - English lines a few pixels too wide;
  - small Japanese text in English lines;
  - English letter pairs such as fi, which the original joins;
  - English italics leaning too little.
- Fixed the English patch:
  - boss nameplates from stage 4 on showing another boss;
  - a doubled percent sign in spell card names;
  - the size and place of "？？？？？" for unseen spell cards.
- Fixed drawing that differed slightly from the original's:
  - stage fog too dark in places;
  - faint noise in stage backgrounds, such as stage 4's swirl;
  - faint noise along enemy trails;
  - faint noise in sprite colors and edges;
  - 3D backgrounds and sprites a pixel off;
  - the extra stage's background a pixel too big;
  - shapes orbiting enemies a fraction of a pixel off;
  - Marisa B's bomb lasers a fraction of a pixel off;
  - the border sign's pulse a frame early;
  - a bomb's tint staying one frame too long;
  - colors of shrunk screen captures.
- Fixed the menus:
  - the last character of a full replay date missing;
  - key configuration rows with the same number not swapping;
  - the key configuration's start button showing 07, not 04;
  - the default menu and skip buttons swapped.

## 1.1.0 (2026-12-14)

- Changed patches that change play: replays now save with them too.
- Changed the `Patches folder` line of `--help` to `Mods folder`.
- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed a potential crash when a game ends.
- Fixed occasional crackling in the music and sound effects.

## 1.0.2 (2026-12-08)

- Fixed the Graphic option, which Left and Right now switch between
  32Bit and 16Bit; 16Bit draws in 16-bit color.
- Fixed a faint tint on the last frame of color fades.
- Fixed the pause and continue menus, which did not blur and dim the
  game behind them.
- Fixed a stage clear on the frame of the last death, which lost its
  bonus.
- Fixed the chosen row of the replay, stage and practice menus, which
  lacked the highlighted font.
- Fixed the replay speed beside the frame rate, which showed before the
  first measurement.
- Fixed the title menu after the Phantasm splash, which slid in a frame
  late.

## 1.0.1 (2026-11-29)

- Added the web player, which plays the game in a browser.
- Added folder selection to the web player.
- Added support for zip files to `--data`: a zip of the game folder,
  read without unpacking, with music streamed from the zip.
- Added the punctuation and international keys of Japanese keyboards to
  the keys that `config.ini` bindings can name.
- Changed web audio playback to reduce interruptions during slow frames.
- Fixed a brief background jump when the scrolling stage camera resets.

## 1.0.0 (2026-11-20)

- Added th07, compatible with original-format replays.
- Added the optional replay_desync fix, on by default: replays keep
  their saved stage scores, and replays recorded with VsyncPatch no
  longer skip a line of dialogue after a pause.
- Added the optional input_lag fix, off by default: the game acts on a
  button press a frame sooner, as with VsyncPatch.
- Added native packages for Windows, Linux and macOS.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth07.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
