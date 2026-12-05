# th07 changelog

## Unreleased

- Fixed the Graphic option: Left and Right switch it between 32Bit and
  16Bit, and 16Bit draws in 16-bit color.
- Fixed a faint tint left on the last frame of color fades.
- Fixed the game behind the pause and continue menus, which is blurred
  and dimmed as in the original.
- Fixed a stage clear on the frame of the last death, which lost its
  bonus; the bonus is added as the continue menu closes, as in the
  original.
- Fixed the chosen row of the replay, stage and practice menus, which
  now shows in the highlighted font as in the original.
- Fixed the replay speed beside the frame rate, which showed from the
  first frame of the first replay instead of from the next measurement.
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
