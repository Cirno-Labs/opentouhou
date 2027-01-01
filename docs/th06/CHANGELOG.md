# th06 changelog

## Unreleased

- Added the original's MIDI music, played through a SoundFont, the
  player's own SC-88 or SC-88Pro ROMs, or a system MIDI port.
- Fixed "%%" in English text, which showed both percent signs.

## 1.4.0 (2026-12-28)

- Added reading the data from a zip beside the program.
- Added dropping the data on the program.
- Changed the choice of language by the system language to include a
  language pack that another pack needs, such as English under German.
- Changed the packages to ship othpatch 1.2.0.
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
- Changed the sound effects to free all at once on quit, which is
  faster.
- Changed the replay menu's undefined slowdown to read `-nan%`, where
  the original shows a garbled `-1.#IO%`.
- Improved the smoothing at high refresh rates of:
  - fading sprites;
  - scrolling textures, such as the stage backgrounds;
  - the boss's "Enemy" label and health bar;
  - the dialogue box as it opens;
  - the power gauge;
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
- Fixed drawing that differed slightly from the original's:
  - the score, power and other values at the right;
  - faint noise in rotated sprites such as spell card backgrounds;
  - faint noise in sprite colors and edges;
  - 3D backgrounds and sprites a pixel off;
  - effects circling in 3D a pixel off;
  - stage 3's columns of yellow lights, hidden in the original;
  - the play area's edges darkened by a bomb's screen shake;
  - item scores over the play area's top edge during a shake;
  - colors of shrunk screen captures.
- Fixed the menus:
  - a one-frame blank screen when leaving the music room;
  - key configuration rows with the same number not swapping;
  - the key configuration's menu button showing 07, not 04.
- Fixed a damaged sprite file taking gigabytes of memory to fail.

## 1.1.0 (2026-12-14)

- Changed patches that change play: replays now save with them too.
- Changed the `Patches folder` line of `--help` to `Mods folder`.
- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed occasional crackling in the music and sound effects.

## 1.0.4 (2026-12-08)

- Fixed a faint tint on the last frame of color fades.
- Fixed a stage clear on the frame of the last death, which lost its
  bonus.
- Fixed distant effects, such as the squares around Rumia, which lacked
  the stage's fog.
- Fixed the pause and continue menus, which did not blur the game
  behind them.
- Fixed the default joystick buttons: pause is button 4 and skip
  button 3.
- Fixed the Graphic option, which Left and Right now switch between
  32Bits and 16Bits; 16Bits draws in 16-bit color.
- Fixed the key configuration's Default row: it sets shot and focus on
  button 0, bomb on button 1 and unbinds the rest.

## 1.0.3 (2026-11-29)

- Added the web player, which plays the game in a browser.
- Added folder selection to the web player.
- Added support for zip files to `--data`: a zip of the game folder,
  read without unpacking, with music streamed from the zip.
- Added the punctuation and international keys of Japanese keyboards to
  the keys that `config.ini` bindings can name.
- Changed web audio playback to reduce interruptions during slow frames.

## 1.0.2 (2026-11-20)

- Added loading of font files that you put in `opentouhou/fonts/` of
  the game folder, in place of fonts of the same name.
- Changed the program icon to a redrawn Remilia with an outline that
  stays visible on dark backgrounds.
- Changed package documents to `oth06_readme.txt` and
  `oth06_licenses.txt` so they do not replace the original game's readme.
- Changed the conversion of music and sound effects to the output rate,
  which keeps their high frequencies.
- Changed the text font to MS Gothic, as in the original, when the
  system has it, and to the bundled IPAGothic otherwise, instead
  of BIZ UDGothic.
- Changed the text of `--help` and of command-line errors to a new
  format.
- Changed the packages to ship othpatch 1.0.1.
- Fixed the missing frame rate display at the bottom of the screen, as
  in the original, outside ending scenes; `[game] show_fps` hides it.
- Fixed a gamepad or joystick button bound to both shoot and focus: it
  now focuses only after it is held for 8 frames, as in the original.
- Fixed some textures looking darker than in the original.
- Fixed transparency in translated textures.
- Fixed JPEG background colors and shading.
- Fixed a black screen showing instead of the startup logo.
- Fixed the timing of the startup logo's fade into the title screen.
- Fixed how stage backgrounds fade into fog with distance.
- Fixed faint, almost transparent sprite edges that the original does
  not draw.
- Fixed texture distortion and color seams across sprites and
  backgrounds, which split along the wrong diagonal.
- Fixed overlapping sprites drawing in the wrong order, and items, the
  player, bombs and spell card backgrounds showing outside the
  playfield.
- Fixed background fades starting from black instead of from the
  previous frame.
- Fixed sprites, the power bar, the dialogue box and translator notes
  sitting half a pixel off.
- Fixed enemies flashing white when player shots hit them, and sprites
  sampled without the original's smoothing.
- Fixed orbiting boss effects in dark, saturated colors instead of the
  original's pale tints.
- Fixed the spacing of bold translated text.
- Fixed the shading of text in spell names, dialogue and stage titles.
- Fixed the placement of translated stage and song titles.
- Fixed the shape of translator notes, and their weight in fonts that
  patches bring.
- Fixed the alignment of translated stage labels, bonus notices and
  spell card bonus labels.
- Fixed the colors of highlighted entries in the title, options and
  pad button menus.
- Fixed the options menu showing no color depth as chosen: it now shows
  32-bit color.
- Fixed the right half of translated Music Room comments.
- Fixed score widths and the untranslated clear label on translated
  results screens.
- Fixed the brightness of entries in the shot type select and the
  results menu.
- Fixed the selected rows of the replay menu, which showed in pink
  instead of the original's white selection font.
- Fixed dark lines along the edges of sprites, such as through the
  player select portraits, with smooth scaling and interpolation.

## 1.0.1 (2026-11-15)

- Fixed the message about missing game data on macOS when macOS starts
  a temporary copy of the program: it now tells how to stop that.

## 1.0.0 (2026-11-13)

- Added th06, compatible with the original down to its replays: the 17
  world record replays play back frame for frame.
- Added native packages for Windows, Linux and macOS.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys and gamepad buttons.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth06.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
