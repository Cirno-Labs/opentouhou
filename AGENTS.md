# Working on opentouhou

Most code here is written by agents. Every rule for a change is in
[CONTRIBUTING.md](CONTRIBUTING.md): read it first, and the design
documents that it lists. This file adds only what is specific to
agents.

# Shaping work

- Before writing code, settle the module map and the public headers
  yourself: types, names, signatures and how errors are reported.
  Follow CONTRIBUTING and the shape the other games already have.
  Write the design into the worker's brief and the review notes; the
  user judges it in review. Agree it in chat first only when the user
  asks for that upfront.
- Work one area at a time. Look at every module in the area, settle
  the layout and names for all of them together, then build the area
  as one pull request.
- Start workers only after the design is written down, and run one at
  a time.

# Checking your work

- Run `prek -a` and `just test` on each commit of a series, not only on
  the last.
- Before review, reread every comment the change adds against the
  Comments section of CONTRIBUTING, as someone new to the code would.
  Agents' comments drift long and dense; cut them back:
  - A header comment says what the function or type does for its
    caller, in a few lines. How the code does it goes in the .c, next
    to that code. Detail a maintainer needs, such as a format or an
    ordering rule, moves there rather than being deleted.
  - A field that needs a comment gets its own, above it. Never
    describe the roles of several fields in one sentence, and never
    add a comment that only restates a field's name.
  - A sentence lists at most three things. A longer set becomes
    separate sentences, or a reference to the document that lists it.
- A port is finished, and ready for release, only when it passes this
  gate:
  - Every menu, stage, boss, playable character, difficulty, practice
    mode and ending of the original is captured from it as an `.othtc`
    case in opentouhou-cases: menu cases from input scripts, run and
    practice cases from replays.
  - The port matches every case row for row (`just replay::check`).
  - The comparison with the original (the compare-retail skill)
    compares every frame of the port with the original's, for every
    case. Each difference is fixed, or written down as a deliberate
    deviation.
  - Where thcrap has an English patch for the game, the same holds
    with it: `_en` cases captured from the original running under
    thcrap with lang_en, against the port with the same patches.
- Unit tests are self-sufficient: they build their inputs in code and
  never read the original game's files, since CI has no game data. The
  replay cases and the compare with the original check the port against
  the real data.

# Safety

- The original game data is the user's, never in git, and has no backup.
  Read it; never write, move or delete it, and never commit any of it or
  anything derived from it (images, sounds, scripts, traces). Copying it
  read-only to the user's own machines, for checks there, is allowed.
- Constants compiled into an original executable (tables, masks, sprites
  in its data segment) are code: port them as static arrays. Data files
  stay out.
- No destructive git commands (`reset --hard`, `checkout --`, `clean`,
  `push --force`, ...) unless a person asks for them in the
  conversation.
- Never revert or reorder a person's edits unless they ask.
