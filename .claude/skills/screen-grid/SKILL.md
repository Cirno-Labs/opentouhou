---
name: screen-grid
description: >-
  Compare the port's screens with the original game's, frame by frame, for a
  set of replay cases, and show every frame that differs in a browser. Use
  when checking menus or other drawing of a Windows game (th06, th07, th08)
  against the retail game, or when the user asks for a lockstep run or a
  screen grid.
---

# Run cases in lockstep

A run (a grid) is a directory outside the repository with one directory
per case: `CASE/retail/shots/` and `CASE/native/`, where the harness
writes `report.ini` with its `[lockstep]` counts, `frames.tsv` (every
frame that differs) and the kept pairs (`shots/`, `delta/`).
`tools/screen_grid/screen_grid --help` gives every option, and
docs/REPLAY.md describes lockstep.

Arguments: the game, the directory of its original data, the targets
(case files, directories of them, or a game such as `th08`) and the run
directory. Ask for any that is missing; do not guess the data or case
paths.

1. Build both backends: `just replay::build GAME` for the retail one, and
   the native one for the platform.
2. Run both sides of each case at once:

   ```sh
   tools/screen_grid/screen_grid lockstep RUN TARGETS... --data DATA --jobs 4
   ```

   On a remote Windows host, `just replay::lockstep-remote` does the same
   (docs/REPLAY.md).
3. Copy the run into one flat folder, which reads without tools:

   ```sh
   tools/screen_grid/screen_grid export OUT RUN
   ```

4. Show it in a browser: `tools/screen_grid/screen_grid serve OUT/RUN`
   (or the run itself), `--host 0.0.0.0` for other machines. The cases
   sort worst first; "all cases" lists every differing frame of the run.
   Keys: `j`/`k` next and previous frame, `n`/`p` next and previous kept
   pair, `f` flips original and port, `b` brightens the delta, `x` shows
   the bounds, the wheel zooms and a drag pans.

Report each case's differing frames and largest delta, and the address
that serve prints. When the user asks about a frame, give its case and
frame as the page shows them.

## Rules

- The original game data is read only. Never write into its directory.
- Screenshots and runs are derived from the original game: they never go
  into git, a pull request, an issue or any public place.
- Run one lockstep run at a time on a machine; a run is heavy.
