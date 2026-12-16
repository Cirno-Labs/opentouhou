---
name: compare-retail
description: >-
  Compare the port's screens with the original game's, frame by frame, for a
  set of replay cases, and show every frame that differs in a browser. Use
  when checking the drawing of a Windows game (th06, th07, th08) against the
  original, or when the user asks to compare a case with retail.
---

# Compare cases with the original

`tools/compare_retail/compare_retail run` plays each case on the original
(retail) and on the port at the same time and compares every frame. A run
is a directory outside the repository with one directory per case:
`CASE/retail/shots/` and `CASE/native/`, where the harness writes
`report.ini` with its `[lockstep]` counts, `frames.tsv` (every frame that
differs) and the kept pairs (`shots/`, `delta/`).
`tools/compare_retail/compare_retail --help` gives every option, and
docs/REPLAY.md describes the comparison.

Arguments: the game, the directory of its original data, the targets
(case files, directories of them, or a game such as `th08`) and the run
directory. Ask for any that is missing; do not guess the data or case
paths.

1. Build both backends: `just replay::build GAME` for the retail one, and
   the native one for the platform.
2. Compare:

   ```sh
   tools/compare_retail/compare_retail run RUN TARGETS... --data DATA \
       --jobs 4 --flat OUT
   ```

   `--flat` also writes the run as one flat folder, OUT/RUN, which reads
   without tools. On the remote Windows host, `just
   replay::compare-retail GAME CASES... --out OUT` does the same and
   brings the run back flat (docs/REPLAY.md). `compare_retail export`
   flattens an older run. To compare again and again, store the
   original's frames once with `just replay::capture-retail GAME
   CASES...` (`compare_retail capture`) and compare the port alone with
   `just replay::compare-stored GAME CASES... --out OUT`
   (`compare_retail run --stored`); it skips a case whose stored frames
   are missing or stale.
3. Show it in a browser: `just replay::compare-view OUT/RUN` (or the
   run itself), `--host 0.0.0.0` for other machines. The cases
   sort worst first; "all cases" lists every differing frame of the run.
   Keys: `j`/`k` next and previous frame, `n`/`p` next and previous kept
   pair, `f` flips original and port, `b` brightens the delta, `x` shows
   the bounds, the wheel zooms and a drag pans.

Report each case's differing frames and largest delta, and the address
that view prints. When the user asks about a frame, give its case and
frame as the page shows them.

## Rules

- The original game data is read only. Never write into its directory.
- Screenshots and runs are derived from the original game: they never go
  into git, a pull request, an issue or any public place.
- Compare one run at a time on a machine; a run is heavy.
