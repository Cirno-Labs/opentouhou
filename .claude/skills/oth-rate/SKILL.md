---
name: oth-rate
description: >-
  Rate an area of the code blind (games, stg, pc98, core, a range such as
  th01..th05, or all) at a ref, with two oth-rate agents on a clean checkout,
  and put their scores side by side. Use when the user asks for a rating.
---

# Rate an area blind

Arguments: the area, the ref, and optionally `like thNN` for a reference
game. The area and the ref are required; when either is missing, ask for
it and do not guess.

1. Check the ref out alone, outside any branch the work uses:
   `git fetch`, then
   `git worktree add --detach .claude/worktrees/oth-rate <ref>`.
2. Spawn two `oth-rate` agents in parallel, each told only: "Rate <area>
   in the checkout at <absolute path of that worktree>", plus "like
   thNN" when given. Nothing else: no plans, no earlier scores, no
   hypothesis.
3. When both report, show one table: each criterion, each overall and
   each similarity score per rater, then the departures and outliers
   both raters name, then those only one names. Quote their reasons;
   add none of your own.
4. Remove the worktree: `git worktree remove .claude/worktrees/oth-rate`.
