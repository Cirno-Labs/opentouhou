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
- A port is finished only when every menu, stage, boss, playable
  character and difficulty of the original is captured from it as an
  `.othtc` case in opentouhou-cases, and the port matches every one.
  Until then, the port is not ready for release.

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
