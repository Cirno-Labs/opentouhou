---
name: screen-grid
description: >-
  Compare the port's screens with the original game's, frame by frame, for a
  set of replay cases, and write a page that shows every pair of screenshots
  that differs. Use when checking menus or other drawing of a Windows game
  (th06, th07) against the retail game, or when the user asks for a screen grid.
---

# Make a screen grid

A grid is a directory outside the repository with one directory per case:
`CASE/retail/shots/`, `CASE/native/shots/`, and the comparison that the
harness writes into `CASE/native/` (`shots.tsv`, `delta/`, `xor/`).
`tools/screen_grid/screen_grid --help` gives every option.

Arguments: the game, the directory of its original data, the case files
(files or directories of `.othtc` files) and the grid directory. Ask for
any that is missing; do not guess the data or case paths.

1. Build both backends: `just replay::build GAME` for the retail one, and
   `just build-linux` for `build/linux/debug/GAMEnative`.
2. Replay the retail side. Wine runs share one prefix, so keep one job:

   ```sh
   xvfb-run -a tools/screen_grid/screen_grid run GRID CASES... \
       --side retail --data DATA
   ```

3. Replay the native side, which compares each screenshot with the
   retail one. `--system-fonts` lets the port draw text with the same
   system fonts as the original, such as MS Gothic, when fontconfig
   finds them:

   ```sh
   xvfb-run -a tools/screen_grid/screen_grid run GRID CASES... \
       --side native --data DATA --system-fonts --jobs 6
   ```

   A rerun of one side replaces only that side of the cases it names.
   Logs are `GRID/CASE.SIDE.log`. A case under 300 frames takes a
   screenshot every frame, a longer one every 10th; `--shots` overrides.
4. Summarize and write the page:

   ```sh
   tools/screen_grid/screen_grid diff GRID
   tools/screen_grid/screen_grid browse GRID --title "GAME menu diffs"
   ```

   `diff` writes `GRID/pairs.json` and prints the counts: cases with no
   difference, differing pairs, distinct ones after identical images fold
   together, and pairs that miss a side. `browse` writes
   `GRID/index.html`. For a grid that must stay unchanged, give `diff
   --out` and `browse --summary` and `--out` a file elsewhere; the page
   finds the images by its path to the grid.
5. Open the page in a browser. The list on the left sorts pairs by
   pixels times largest delta, pixels, delta, case or repeats, and filters
   by case and minimum. Keys: `j`/`k` next and previous, `f` flips the
   left image to native, `z` zooms, `g` toggles the thumbnail grid.

Report the summary line and the page's path. When the user asks about a
pair, give its case and frame as the page shows them.

## Rules

- The original game data is read only. Never write into its directory.
- Screenshots and grids are derived from the original game: they never go
  into git, a pull request, an issue or any public place.
- Run one grid at a time on a machine; a run is heavy.
