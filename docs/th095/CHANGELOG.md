# th095 changelog

## Unreleased

- Fixed "%%" in English text, which showed both percent signs.
- Fixed the music fading out over one second instead of two as a scene or
  replay starts.
- Fixed the scene's music starting before the select or the replay browser
  has faded out.
- Fixed the shot sounds of enemies whose scripts set none, which played the
  player's shot sound or nothing.
- Fixed the camera's focus sounds playing on after a photo or after the
  faster charge ends.
- Fixed the sounds of the camera, the charge items and Aya's death playing in
  the scenes whose script mutes them.

## 1.0.1 (2026-12-28)

- Fixed the blue tint of the hint text's shadow in the failed menu.
- Fixed the camera's charge showing a hundreds digit below 100%.
- Fixed the dark edges of printed photos in the album and the result screens.
- Fixed the edges of a print that is smaller than the one before it in its slot.
- Fixed the seams of tilted stage floors falling on other pixels.

## 1.0.0 (2026-12-28)

- Added th095, compatible with original-format replays and best shots.
- Added native packages for Windows, Linux and macOS.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F3 to switch between sharp, smooth and integer scaling.
- Added F4 to turn the smoothing between frames on or off.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added screenshots in PNG or JPEG with F12 or Print Screen.
- Added rebindable keys, gamepad and joystick buttons.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added `--tick-rate` to run the game slowly, to see the smoothing.
- Added reading the game data from a zip of the game folder.
- Added your own font files in place of the fonts that the game uses.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth095.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
