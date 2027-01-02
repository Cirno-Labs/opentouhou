# Replay harness

The replay harness checks that a game does the same thing on every run,
frame for frame. It drives the game with scripted input, samples game
state after every calc, and takes screenshots on request. Shared code
knows no game: a game adds one description and one port per backend.

Every run sees the same date and time, on the native and the retail
backends alike: 2000-01-01 00:00:00 UTC at the first frame, advancing
with the frames played (`Game_GetDate` in
[game.h](../replay/harness/game.h)). The time zone is UTC, so the dates
in score and replay rows match at the same frame on every run. The
PC-98 games take the date that a case records; under DOSBox, a case
that records none sees the emulator's date.

## Running

`tools/harness capture` runs a game with an input script or a person's
play and writes a new case; `tools/harness replay` runs a case and
compares each state row with the case's. `tools/harness --help` and the
help of each verb give their options and exit status, and
[backend.h](../replay/harness/backend.h) the command line of the backend
programs that the tool starts.

A capture replaces its destination only after the backend succeeds and
writes a nonempty case file. A failed capture keeps an existing case.

Every PC-98 run hides the original's saves from the game, on both
sides, so cases replay the same on any data. Each game names its saves
once, in its `replay/thNN/harness.h`; a file that a case stages still
shows.

A capture can stage files among the game's, such as a replay in a replay
slot, and the case keeps them, so every replay starts from the same
files. A capture with `--shots FRAMES --out DIR` also saves screenshots
in `DIR/shots/` during recording. Screenshots stay outside the case.
A scripted capture or replay draws nothing after its last requested
screenshot. Live captures keep drawing. A capture or replay with
`--fast` draws only the frames just before each screenshot, and has the
game repaint its whole screen as they start, so its screenshots are
close to a full run's, not exact.

A case can start the game's first run at a chosen state instead of
playing up to it, such as a boss stage with spare lives: the script's
`start NAME VALUE` lines set the game's start fields, which the case
keeps in `[start]`. Each backend's port writes the same values in memory
at the same point, as the run begins, and never changes a file. th01's
fields are in [fields.h](../replay/th01/fields.h); its port sets them in
the resident block before REIIDEN's first instruction, and in the
session as native gameplay begins. Its boss_hp and stage_time fields
differ: the port writes them over the HP that each boss's setup sets and
the time that each stage's timer starts with, right after the game sets
them, on both backends. th10's fields, in
[fields.h](../replay/th10/fields.h), are `rng_seed` and
`effect_rng_seed`: both ports set the gameplay RNG and the effects' RNG
to them as the title starts, in place of 0. The menus draw no gameplay
value, so a script that plays a replay's keys live from the title,
started on the seed of the replay's first stage, plays its run. Its
third, `stage_states N`, names the replay slot `replay/th10_NN.rpy`,
which the case stages: a capture batch stages there the sibling `.rpy`
of a script that names it, which `replay::make-cases` copies along, and
fails the script without one. At each stage's first calc the run, still
live, takes that replay's stage record as the original's playback puts
it: the player's place, its history, options and focus, the RNG's seed
with a new count, and the score, power, faith and its gauge, lives,
rank, continues and the extends that the score gave. The retail port
loads the replay with the original's own Replay::Load and puts the stage
through the playback branches of its Replay::BeginStage and
Replay::StartStage. The original records the keys of calcs
that its playback never runs, such as a slower load of the next stage,
so a replay's stages part from the keys alone; with its stage states, a
script of each stage's keys from its first calc follows the replay's run
through every stage and on into the ending. Cases that set every field
to what the run would have anyway match the cases that set none, row for
row.

A run can load patches above the game's files, such as the English
translation. `--mods lang_en` on a capture, or the script's `backend
patches IDS` line, names them, each loading with what it needs.
`--patches DIR` gives the folder that holds them as
`DIR/<game>/<id>.zip`, as othpatch installs them, or as a folder
`DIR/<game>/<id>/` with a `patch.ini`; a zip wins over a folder.

`DIR` may also be a list of folders joined as in `PATH` (with `:`, or
`;` on Windows). Each patch comes whole from the first folder that has
that `<id>` for the game, and what a patch needs may sit in another
folder. The
folders are never merged file by file: the mod stack alone lays patches
over each other. opentouhou-cases carries patches of its own in
`patches/<game>/<id>/`. A replay or capture of a case in the repository
adds that folder after the folders given, unless they list it; the main
folder is always given.

The case keeps the ids in `[backend]` as `patches`. Every replay loads
the same patches and fails, naming the patch, when no folder has it;
`$OPENTOUHOU_PATCHES` stands in for it, so that `replay::check` replays
such cases too. The native backend opens them with the port's own mod
loader (`Mods_OpenStack` of `core/mods.h`), with every other patch of
the folder left out; given several folders, `tools/harness` hands it one
temporary folder of links to the chosen patch folders. The
retail backend injects thcrap, from the folder that `--thcrap` or
`$OPENTOUHOU_THCRAP` gives, into the original before its own DLL, with a
run configuration that `tools/harness` writes into the output directory
as `thcrap.js`: the patches in the order that they apply, each after
what it needs. thcrap goes first so that the DLL's import hooks sit above
thcrap's and the overlay still takes every file call. thcrap runs
offline: the run configuration names local folders, and the launcher
never starts thcrap's updater. Cases with mods carry the suffix `_en`
for the English translation.

thpatch's patches still change upstream, so a case with mods replays
only against the patches that it was captured against. The patch server
at <https://patches.opentouhou.org/> keeps copies of the patches:
`newest/`, which othpatch installs, and a pinned copy, which the cases
are captured against. The pinned copy is named by its date and a short
hash, such as `20260711-a3f9c1/`, and opentouhou-cases names it in
`patches-pin.txt`. Each copy holds a folder per game, such as `th06/`,
with every patch for that game as `<id>.zip`, and `thcrap/`, the thcrap
patches that the copy was built from, laid out as a thcrap server.

    tools/harness fetch-pinned ~/pinned [PATCH...]

installs the pinned copy that `../opentouhou-cases/patches-pin.txt`
names (`--cases` or `$OPENTOUHOU_CASES` give another checkout, `--pin`
another copy): each patch that it names, such as `lang_en`, every patch
without one, with the patches that they need, as
`~/pinned/<game>/<id>.zip` for each game that has them. It also installs
the thcrap patches that the original loads for each of their languages,
thpatch's patch of the language with what it depends on, as
`~/pinned/thcrap/repos/<repo>/<patch>/`. Each zip keeps the date and
size that the server listed for it in `<id>.stamp` beside it, and each
thcrap folder in its `stamp.txt`, so a second run downloads only what
changed; `--server` reads another server, a URL or the folder that it
serves. The patches then come from
`--patches ~/pinned:../opentouhou-cases/patches`, and the retail
backend reads the thcrap stacks from `--thcrap`, whose `repos/` holds
the fetched tree. `compare_retail/remote` runs `fetch-pinned` on the
WSL side and stages the patches, and the thcrap tree, for Windows.

Moving the pin copies `newest/` to a new folder on the server and writes
its name to `patches-pin.txt`; capture again every `_en` case in the
same step. When the server no longer has the folder that the cases name,
`fetch-pinned` fails and says that the pin moved. A case itself records
no version of the patches: one captured against other patches fails its
row check like any other difference.

`tools/harness capture --rpy` captures a case that plays one of the game's own
replay files: it stages the file at the slot that `replay/GAME/rpy.ini`
names and plays the input script that it names, which selects the slot
and lets the replay play. The harness itself never reads a replay file.

The recorder, such as `th06record`, `th07record` or `th01record`, plays
a run with a bot on the native game and saves it in the game's own
format: th06-th09 write a `.rpy`, th01-th05 a case script for
`tools/harness capture`. The recorder plays holds of roles (shoot,
focus, bomb, strike and the four directions), and no behavior of its
own: it searches the holds directly against the game's score.
`replay/GAME/bot.ini` maps each role to the game's buttons, with one
word per frame, so a role can be a sequence such as th01's bomb.
[bot.h](../replay/bot/bot.h) gives the format.

The recorder runs a plan: a header line `game NAME`, then one step per
line, `VERB [ARG] [until GOAL] [KEY VALUE]...`, with `#` comments.
`--plan FILE` reads it from a file, or from the plan attachment of a
case, and `-e TEXT` takes it inline. A plan walks the game's real menus
from boot, as a player would. A practice run of each game:

```
game th06
practice reimu a normal 1
enter
search budget 300 seed 5
save replay
```

```
game th07
practice sakuya b hard 2
enter
search budget 300 seed 5
save replay
```

```
game th08
practice magic_team normal 1
enter
search budget 300 seed 5
save replay
```

```
game th01
enter
set stage 19 route 0 lives 6 bombs 9 boss_hp 18
start
search until score 8 budget 300 seed 5
save replay
```

```
game th02
enter
set lives 5
start defense
search budget 300 seed 5
save replay
```

```
game th04
enter
start normal reimu a
search budget 300 seed 5
save replay
```

The verbs:

- `tap BUTTONS` holds buttons of the game's input schema, joined by
  `+`, for `hold` frames (2), then nothing for `wait` frames (0),
  `repeat` times (1). With `until GOAL` in place of `repeat`, it taps again
  and again up to the goal.
- `wait FRAMES` presses nothing for that many frames, and `wait until
  GOAL` up to the goal. Goals are `stage
  SLOT`, `scene NAME` (the scene on top, named as the game's SCENE
  values in lower case, such as `select` or `gameplay`), `frame N`
  (from boot) and `score N`.
- `input FILE [until GOAL]` plays a button script once from the current
  frame. FILE contains `frames N` and `input FRAME BUTTONS` lines;
  frame zero is the start of this step. Buttons use the same schema
  names as `tap`; intervals before the first input are neutral. It
  stops at the goal, checked before each frame, or at EOF. EOF adds no
  tail and need not meet the goal; a later step can supply the tail.
  Continue prompts do not stop playback. Start fields, backend options,
  pad, key, fps, date and clock lines are rejected. Extracting a segment
  from a case requires checking its clock schedule first and preparing
  a relative button-only script. The recorder keeps its own clock;
  this command never searches or steers a seed.
- `file SRC as NAME` adds the file SRC to the game's user files as
  NAME, as a case's `files/NAME` reach them, such as a replay for the
  game's replay menu. It reads SRC as the plan is parsed, and comes
  before the steps that play. A file that a plan names is an attachment
  of its case when the plan is one, else a path beside the plan file.
- `rpy FILE` plays the game's own replay FILE live (th06-th09), from the
  first stage of its run, which the plan entered with the same
  difficulty and shot. It steers the generator to the seed that the
  replay's first stage starts on, by restarts from the pause menu that
  forks of the game measure ahead, then plays each stage's presses,
  checked to start on the replay's seed; past them it holds shoot, or
  skip through a dialogue. Where restarts alone cannot reach the seed's
  parity, as their restarts and stage frames draw even counts, th07 and
  th08 lose a run and save a replay, which draws an odd count. th08
  also times each stage's handover, whose frame decides the next
  stage's seed, and answers the choice of final stage after stage 5
  toward the replay's. It ends at its goal, such as `until stage 6`,
  else when the game is cleared or the run ends.
- `lose` flies up into the stage without shooting until the last life
  is lost, or until its goal, such as `until scene ending`.
- `set FIELD VALUE...` sets start fields of the game's harness, which
  the game applies as its run starts, as it does a case's `[start]`.
- `unlock` opens what a full save has open (th06-th08): it clears every
  stage, so that each title entry, Extra and practice stage is open. A
  run starts from a fresh save, as the original's first boot does, and
  a replay recorded on one plays the same only from one.
- `enter` marks the run's start: the frame from which `save replay`
  saves the game's own replay (th06-th08) or a case script (th01-th05).
  PC-98 plans enter at boot, as case scripts play from boot.
- `search` grows the run by Monte Carlo tree search over prefixes
  without a setback, such as a lost life, made of random and mutated
  segments of holds; its key `seed` seeds the search. Each game scores
  its runs: th01 by the boss's phase or the cards removed, th02 by the
  stage and then the game's score, th06-th08 by a clear and then the
  game's score; among runs that score the same, the shorter one wins,
  so a run gains nothing by waiting. The run ends with the game, at the
  game's frame cap, or at the step's goal, such as `until score 8`;
  when the search runs out first (after `budget` candidates, or the
  game's own budget), the recorder keeps its best run. With `minimize
  yes`, the search keeps only segments that add a setback, for a game
  over. [search.c](../replay/recorder/steps/search.c) describes it.
  A future `until frame N` goal caps the committed prefix at N; speculative
  lookahead can still explore later frames.

  In th04, boss phase transitions and actual HP lost rank before points.
  In Extra, surviving Gengetsu's last timed attack is progress even
  while the stage script's frame counter is stopped. A completed clear
  outranks an active fight; a Game Over gets no phase or time progress.
- `save script` or `save replay` writes the input script from boot or
  the game's own replay of the run to `--out`.

A game also gives expansions: a step such as `practice` stands for the
steps of a body that the game declares in its `replay/GAME/recorder.c`,
written in the plan language, with the step's arguments in place of
`$PARAM`. An argument is the name a player sees, such as `reimu` or
`normal`; the game maps it to the presses that pick it in its menu,
which a `tap` repeats. A body may use other expansions, so each game
gives one expansion per menu and builds its runs from them; an
expansion that uses itself, or a nesting deeper than 8, fails as the
plan is parsed, with the chain of expansions and the line.

th06, th07 and th08 give:

- `title ENTRY` from boot: unlocks, then picks the title menu's entry
  by name, such as `start`, `extra`, `practice`, `replay`, `option` or
  `quit`, and th08's `spell_practice`.
- `difficulty D`, `character C` and, in th06 and th07, `shot S` on the
  select screen: `easy` to `lunatic`, `extra` and th07's `phantasm`;
  the characters, th08's teams and, after them, its characters alone,
  such as `barrier_team` or `youmu`; shot `a` or `b`.
- `stage N` on the practice menu, such as `1` or th08's `4a`.
- `replay SLOT` on the replay menu: the slot's index in the menu, whose
  replay plays from its first stage (at normal speed in th07 and th08).
- `start` (th06 and th07: `CHARACTER SHOT DIFFICULTY`; th08: `CHARACTER
  DIFFICULTY`) into the first stage of a game, and `practice` with the
  same arguments and a stage into a practice stage. `start` keeps the
  fresh save; `practice` unlocks by way of `title`.

th06-th08 also give `finish`, from the last stage's clear through the
ending and the staff roll, the score entry and its replay prompt, to the
title. th08 gives `continue`, which answers the continue prompt Yes;
`cheat`, which enters the score browser's unlock cheat from boot and
opens Final B, Extra and the characters alone, as a player can on the
original, where `unlock` exists only in the port; and `extra CHARACTER`,
which walks into the Extra stage as `start` into the first. A run into
the ending from a replay:

```
game th06
start reimu a easy
rpy wr_easy_reimu_a.rpy
finish
save script
```

th09record authors P1 story and Extra runs; the second player sample
stays empty and the game plays P2 by CPU. Its shooting bot role also
holds Skip to advance dialogue during seed steering and search.
It gives `title`,
`difficulty DIFFICULTY`, `character CHARACTER`, `start CHARACTER
DIFFICULTY`, `extra CHARACTER`, `cheat`, `continue` and `finish`.
`cheat` enters the result screen's real unlock sequence; it opens
characters and Extra without counting as a live clear. Match and
network replay authoring are unsupported. `rpy` plans must select the
same mode, difficulty, character, health,
variants and P1 charge setting as the replay. It steers seeds through
real menus; an unreachable seed fails instead of changing
live state. A continued run requires `save script`.

```
game th09
enter
start reimu easy
rpy easy_reimu.rpy
finish
save script
```

Place `enter` before the menus to retain them in the authored run.
`save replay` writes the game's recorded original-format `.rpy`;
`save script` writes the real presses from boot, including menus and
continues. TH09 has nine story rounds and a 400,000-frame plan limit.

th08's ending cases come from plans of this shape, T a character and
each `.rpy` that of a run case; each ends with `finish` and `save
script`:

- `ending_finala_T`: `start T normal`, `rpy finala_normal_T.rpy`.
- `ending_finalb_T`: `cheat`, `start T normal`, `rpy wr_normal_T.rpy`.
- `ending_extra_T`: `cheat`, `extra T`, `rpy wr_extra_T.rpy`.
- `ending_bad_T`: `cheat`, `start T normal`, `rpy wr_normal_T.rpy until
  stage 6b`, `lose`.
- `continue_bad_ending_T`: `start T normal`, `rpy finala_normal_T.rpy
  until frame N`, `lose`, `continue`, `search until scene ending`. N
  falls late in the replay's Stage 6A, before the boss's last attack,
  which ends the stage on its own: 120000 for the barrier team. From
  the start of 6A, the search runs out of candidates first.

A game from Stage 1, Extra, and a replay of the user files, each of
which ends in gameplay; `start` walks the same menus as the first, on
the fresh save:

```
game th06
title start
difficulty hard
character marisa
shot b
wait until scene gameplay
```

```
game th07
start sakuya b lunatic
```

```
game th08
start youmu hard
```

```
game th06
title extra
difficulty extra
character reimu
shot a
wait until scene gameplay
```

```
game th07
title extra
difficulty phantasm
character sakuya
shot a
wait until scene gameplay
```

```
game th08
title extra
difficulty extra
character magic_team
wait until scene gameplay
```

```
game th06
file wr_easy_marisa_a.rpy as replay/th6_ud0000.rpy
title replay
replay 0
wait until scene gameplay
```

```
game th07
file wr_easy_marisa_a.rpy as replay/th7_ud0000.rpy
title replay
replay 0
wait until scene gameplay
```

```
game th08
file finala_normal_alice.rpy as replay/th8_ud0000.rpy
title replay
replay 0
wait until scene gameplay
```

A replay's slot is its index in the replay menu, which lists the
numbered slots and then the `_ud` files. th04 gives `boot` up to the
main menu, `difficulty D` in the options, `title ENTRY`, then
`character C` and `shot S` on the shot selection, and `start DIFFICULTY
CHARACTER SHOT` from them. After a run, `give_up` answers the continue
prompt No, and `finish` takes the ending and the name entry back to the
title menu:

```
game th04
boot
difficulty hard
title start
character marisa
shot b
wait until scene gameplay
```

th05 gives `boot`, `title ENTRY`, `difficulty D` from Normal in the
Options menu, and `character C` from Reimu on the normal selection's
2x2 grid. `column C` and `row C` give the same grid's right/down
counts. `start DIFFICULTY CHARACTER` composes those paths from clean
boot. The stage goals are `1` to `6` and `extra`; attract demos do not
meet a playing-stage goal.

Use a read-only clean data view without `MIKO.CFG` or `GENSOU.SCR`:
those original saves bypass setup and change the menus. The recorder
refuses them; never remove, rename or copy the user's files. A
temporary bwrap view can bind the existing files read-only, omitting
those two names. Include `ZUN.COM` as well as all three DAT archives.
Extra must be unlocked by an actual clear. Its selection starts on
the first unlocked character, so use real grid taps from that origin.

```
game th05
enter
start easy marisa
search budget 300 seed 5
save replay
```

`continue` expects the untouched Game Over prompt: it sends finite
confirmation pulses, then waits with no keys for actual gameplay.
Exhausted credits cannot confirm a new game; the wait fails at the
frame cap. `give_up` refuses Continue and reaches name entry;
`finish` takes an ending and its rolls back to the title.

For case export, use `enter` at boot and `save replay`. The latter
calls the game's save callback and writes `backend clock pinned`,
every declared start and the real setup/Options presses, including
audio choices. Generic `save script` does not call that callback.
TH05 declares no start fields or date/backend-audio overrides;
unsupported declarations fail rather than being silently lost.
Its search score ranks stage, completed ending, boss-phase changes,
actual boss HP lost, points and active gameplay frames. The Stage 4 pair
counts both living bosses until the survivor takes over. Refills,
phase setup and Continue do not count as damage.
Mai's laser cycle, Yumeko's stationary attacks and final ring, Shinki's
wing attacks and final ring, and Extra Alice's final fan rank their
timeout clock before points. Invulnerable hits and destructible hazards
can award points without bringing those attacks closer to their end.

th02 gives `title` up to the shot selection and `shot S` on it
(`mobility`, `defense` or `attack`), and `start SHOT` from them; th01
gives `start`. Both press as their case scripts do. A game from Stage 1
of each:

```
game th01
enter
start
```

```
game th02
enter
title
shot attack
wait until scene gameplay
```

The same plan always gives the same run.

## Recipes

[replay/justfile](../replay/justfile) runs the tools for the usual
checks:

- `replay::native` checks the native backend on its own captures, rows
  and screenshots.
- `replay::check` replays every case of a directory on the native
  backend, in parallel.
- `replay::check-changed` does the same for the cases whose inputs
  changed since they last passed (see "Cached runs" in
  [BUILDING.md](BUILDING.md)).
- `tools/harness check GAME CASES --draw` replays them drawing every
  frame, which needs an OpenGL driver (`SDL_VIDEODRIVER=offscreen`).
  Each case then prints, and the summary sums, the views that
  interpolation could not pair because two different views of one tick
  shared their key, the largest step of a paired camera, and the paired
  quads with a world, with those that blend element by element instead
  of turning, by cause: a zero scale, a shear and a mirror flip.
- `replay::live` captures a person's play of the original.
- `replay::dosbox` checks a PC-98 port against its original on the
  dosbox backend, and `replay::live-dosbox` does it for a person's play.
  `tools/harness capture th01 menu.othtc --backend dosbox --data DATA
  --live` records keyboard play on a local X display (`DISPLAY`). The
  shared backend supports every PC-98 game's bindings, including both
  players of th03. It pins the emulator clock for reproducible replay
  and latches and records host keys once per frame;
  replay supplies the same keys to the Original. Container runs mount
  only that display's socket and the optional `XAUTHORITY` file.
  `OPENTOUHOU_X11_SOCKET` selects a private socket outside `/tmp/.X11-unix`.
- `tools/harness capture-batch` captures a directory of `.rpy` files
  (`--kind rpy`) or input scripts and existing cases (`--kind scripts`)
  on any backend; `replay::make-cases` makes cases the same way on the
  original, headless on a remote Windows host, and `replay::check`
  replays the resulting cases on the native backend:

  ```
  tools/harness capture-batch th01 CASES/th01 CASES/th01 --backend dosbox --data DATA
  just replay::check th01 DATA CASES/th01
  ```
- `replay::coverage` replays every case of a directory on a coverage
  build of the native backend, and lists each source file's share of
  lines run, lowest first, with the functions that no case reaches. It
  needs `llvm-cov` on the machine.
- `replay::dosbox-cow-test` checks that a disk image overlay keeps writes
  in guest RAM and preserves its backing image and adjacent sectors.
- `replay::dosbox-x` builds the patched DOSBox-X of the dosbox backend
  into the local image `opentouhou-dosbox-x`, `replay::dosbox-x-test`
  checks its hooks, and `replay::dosbox-test` checks the backend end to
  end with its test game.
- A script's `backend clock pinned` line runs the original on the native
  backend's clock: each frame lasts as long as a native one, and the
  game's work, such as loading a file, takes no emulated time. The
  original then plays a bot's run, which was searched on that clock, the
  way the port does. The capture writes `clock = pinned` into the case's
  `[backend]`, and every dosbox replay and recapture of the case runs
  pinned by itself; a native replay ignores it. `tools/harness --backend
  dosbox --pinned-clock` pins a capture whose script does not say, and
  fails for a script or case that sets the clock otherwise.
- A script's `backend cycles N` line runs the emulated CPU at N fixed
  cycles per millisecond in place of `dosbox-x.conf`'s 100000, such as
  1000000 for a fast machine. The capture writes `cycles = N` into the
  case's `[backend]`; `tools/harness` hands it to the backend program as
  `--cycles N`, whose launcher writes it into its copy of
  `dosbox-x.conf`, and a run whose `--cycles` differs from the case's or
  script's fails.

The PC-98 dosbox backends use a generated Anex86 BMP from Shinonome 16
as their emulated BIOS font. This selects the same free font environment
as the native backends' built-in fallback. Screenshot comparisons need
the same font environment on both backends.

## Lockstep

A lockstep replay runs a case on the original and on the port at the
same time and compares every frame in memory, with no screenshot on
disk unless a pair differs. It is the last check before a release, and
runs faster than real time: the original is on its frame clock, and so
is thcrap, which fades its translator notes in by it, and the port is
never paced. `--ring FILE` names a file that both runs map
(`replay/harness/frame_ring.h`): the original publishes each frame
into a ring of four slots and waits only while the ring is full, and
the native run takes each frame, compares it with its own, and keeps
the pair when a channel differs by more than `--tolerance` (1 by
default): its own frame, `xor/` and `delta/` in its output directory,
and the original's frame in `--ring-out DIR`'s `shots/`. A run that
ends, fails or runs no frame for 10 seconds (2 minutes before its
first frame) stops the other with an error. `--stop-at-first` ends
both at the first pair that differs.

The original skips a number of calcs as it loads that depends on the
machine's timing, which the port runs at once; a lockstep original
hands each frame's skipped calcs to the port, which runs them before
the frame's calc. `--calcs FILE` does the same without a lockstep run:
a replay on the original writes its skipped calcs there, one `FRAME
CALCS` line per frame with any, and a native replay runs them at those
frames. A native replay without either keeps the port's own load calcs.

`--stored DIR` compares a native replay with frames stored earlier
instead of a live original: the frames of its `--shots` with
`DIR/shots/FFFFFF.png`, as a lockstep run does, into the same outputs
and `[lockstep]` counts, with `--ring-out`, `--tolerance`,
`--max-pairs` and `--stop-at-first`.

`--dump-draws FRAME` writes each draw of that frame to `draws.txt` in
the output directory, on either side, so that a pixel that differs can
be traced to its draw: per draw whether it is pre-transformed, its
world, view and projection, and its vertices as position and texture
coordinates, every float as its bits in hex, then the diffuse color as
ARGB in hex (`ffffffff` for a vertex without one). The port writes its quads,
with `world none` where it has none; the original writes each
`DrawPrimitiveUP` with the transforms set at the time, under Direct3D 9
also each `DrawPrimitive` from a vertex buffer that locks to read, and
its other draws without vertices. The original also writes a `stage` line per
draw: the texture factor as ARGB, then the operation and two arguments
of the first texture stage's color and alpha as the `D3DTOP_*` and
`D3DTA_*` values in hex, which give the color of a draw whose vertices
have none. The frame must draw: give it in `--shots` too,
or run a full lockstep. The dumps diff by draw index. `harness replay`
and `compare_retail run` take it too, and the latter's flat folders keep
each side's dump as `CASE.draws.SIDE.txt`.

A fast replay draws only the frames just before each shot, and also a
frame whose calc leaves a screen copy pending, such as the pause and
continue menus taking the paused game: the copy holds that frame's
screen, as in a run that draws every frame.

`tools/compare_retail/compare_retail run RUN TARGETS...` compares the
port with the original: it runs both sides of each case in lockstep into
RUN, a directory with one directory per case. A target is a case file,
a directory of them, or a game such as `th08` for each case of that
game in the cases checkout (`--cases-dir`).
Each job has a Wine prefix of its own, copied from `$WINEPREFIX`, and
its own Xvfb display:

```
tools/compare_retail/compare_retail run RUN th08 --data DATA --jobs 4
```

Both sides draw with Mesa's llvmpipe, whose pixels the original's and
the port's renderers agree on; a GPU driver rounds the port's frames
differently and makes most pairs differ. Writing a pair costs far more
than comparing it, so a case writes at most `--max-pairs` pairs that
differ (100 by default, 0 for all) and counts the rest: the first pair
that differs, then the strongest, those with the largest difference of
one channel and then the most pixels, so that a frame far off is kept
over many that are off by a little. The native
run's report.ini gains a `[lockstep]` section: the tolerance, the frames
compared, the frames that differ, the first of them, the pairs written,
the largest difference of one channel, the pixels that differ and their
bounds as `box = left,top,right,bottom`.

Among many jobs at once, the original now and then quits or hangs as
it starts. In a lockstep compare, a case whose run fails short of
`--timeout` runs again, up to `--retries` times (2 by default); its
result line then ends in `(try N)`, and the log of failed try N stays
as `NAME.SIDE.tryN.log`. A case that times out is not run again.

`--frames SPEC`, in the grammar of `--shots` (`every:60`, `0,100` or
`@FILE`), compares only those frames: the original hands over only them.
Both sides still draw every frame, since a screen that a game copies or
keeps across frames (a stage clear, a pause menu) holds what the frames
before it drew. The report's `sample` gives
the spec, and `frames` counts the frames compared.

`compare_retail capture STORE TARGETS...` stores the original's frames
of each case once, and `compare_retail run RUN TARGETS... --stored
STORE` then compares the port with them without the original, in a
fraction of a lockstep run's time. STORE holds the stored frames of one
game, one entry per case, named after the case's path under the game's
cases (`--cases-dir`) without `.othtc`:

```
STORE/menu/title_demo_idle/
  store.ini     the case's SHA-256, the frames spec, the SHA-1 of the
                original's executables and of DXVK's d3d8.dll and
                d3d9.dll, the case's mods with the SHA-1 of their
                patches and thcrap, the date of the capture, and the
                shots and calcs it holds
  shots/        FFFFFF.png, the original's frame F
  frames.txt    the stored frames, one per line
  calcs.txt     the calcs that the original skipped, FRAME CALCS
```

capture plays the original alone at `--frames` (every:600 by default),
drawing every frame, and skips a case whose entry is current: the same
case, frames, executables, DXVK and patches. `--force` captures it
again. run `--stored` plays only the port, drawing every frame, with
the stored calcs, compares it at the stored frames and writes the same
run as a lockstep compare; a case whose entry is missing or stale, by
any key but the frames, is listed as SKIP and never compared.

`compare_retail view RUN` shows a run in a browser: its cases, every
frame that differs, worst first by pixels times the largest difference,
and the kept pairs side by side with zoom; all cases at once list only
the frames with a kept pair. RUN is a run or a folder that
`compare_retail export OUT RUN...` wrote: one flat folder per run, with
`summary.txt`, and per case `CASE.report.ini`, `CASE.frames.txt` and
`CASE_FFFFFF_original.png`, `_port.png` and `_delta.png`. Exporting
a run of some cases into a folder that already holds them replaces
those cases' files only, and `summary.txt` lists every case in the
folder, so a fixed case can be run again into a baseline. `--host
0.0.0.0` serves it to other machines; the screenshots come from the
original game, so keep it to a private network. `just
replay::compare-view RUN` runs it.

`just replay::compare-retail`, `replay::capture-retail`,
`replay::compare-stored` and `replay::make-cases` run
`tools/compare_retail/remote` against a remote Windows/WSL host
configured in a git-excluded `.replay-remote.ini`. capture-retail
stores the original's frames of cases (`--frames SPEC`, `--force`) in
`wsl_retail_store/GAME`, and compare-stored compares the port with them
and brings the run back flat with `--out OUT --name NAME`, as
compare-retail does. The run comes back with rsync, which skips the
files that did not change, so the same `--name` again copies only the
new frames; each case of the run replaces its own files in OUT/NAME and
the other cases there stay. The store sits on a Windows drive, a
`/mnt/DRIVE/` path, where the Windows runs read it:

```ini
[remote]
ssh_host = host-alias
wsl_distro = Ubuntu
wsl_work_dir = /path/to/remote/work
win_work_dir = D:\path\to\remote\work
win_python = D:\path\to\python.exe
wsl_data_root = /path/to/game/data
wsl_cases_root = /path/to/opentouhou-cases
# Optional: wsl_git_mirror, wsl_patches_dir, wsl_thcrap_dir, wsl_dxvk_x32,
# patch_server
# The remote fetches the pinned copy that wsl_cases_root names into
# <wsl_work_dir>/pinned, from patch_server if set (a URL or the folder
# that it serves on the WSL side), and stages the thcrap tree in place
# of the repos/ of the Windows copy of wsl_thcrap_dir, if set; whatever
# that repos/ held is replaced. wsl_patches_dir may add folders joined
# with ':'; the remote copies each patch, from the first folder that
# has it, into one Windows folder.
# For capture-retail and compare-stored:
wsl_retail_store = /mnt/c/path/to/retail/store

[game.th08]
data_subdir = th08
```

## Output

A replay writes into its output directory:

```
state.bin        the rows of this run
audio.txt        its audio events, when the port records them
report.ini       its frames, rows and screenshots, the first row that
                 differs with each differing column's expected and
                 actual value and the lists that differ at the next
                 check, its audio events and the first that differs,
                 with --against the count of pairs that differ, and in
                 a run that drew what view pairing could not do
shots/F.png      the screenshot of frame F, F with 6 digits
xor/, delta/     with --against: images of each pair that differs
shots.tsv        with --against: one line per pair
frames.tsv       with --ring or --stored: every frame that differs,
                 one per line, with its pixels, deltas and bounds
work/            every file that the game wrote
```

A replay that fails, such as one whose game quits before the case
ends, still writes `state.bin` and `report.ini` for the calcs it ran,
so `tools/harness rows` can compare them with the case. Screenshots
are PNG files of the logical screen and never go into a case. The
game's directory stays unchanged: the game reads the staged files,
never the player's own saves, and writes into `work/`. A run
fails when `work/` already holds files, since the game would read an
earlier run's saves and settings there. A DOSBox image profile can keep
its disk writes in guest RAM; its game contract states the persistence
policy.

## Code

- [backend.h](../replay/harness/backend.h): the command line, frames, the
  port that each game gives per backend, and the driver's calls.
- [game.h](../replay/harness/game.h): what a game describes, such as its
  bindings, state columns and choices.
- [native.h](../replay/harness/native.h): the native backend, `GAMEnative`.
- [retail.h](../replay/retail/retail.h): the retail backend,
  `GAMEretail.exe` and `GAMEretail.dll`, for an original Windows game.
- [dosbox.h](../replay/dosbox/dosbox.h): the dosbox backend, `GAMEdosbox`
  and `GAMEdosbox.so`, for an original PC-98 DOS game in a patched
  DOSBox-X ([hook.h](../replay/dosbox/hook.h)). `tools/harness --backend
  dosbox` runs it in a container of the image that
  `tools/docker/dosbox_tag` names.

## Cases

A case is one ZIP file, `NAME.othtc`, with every entry deflated, so
`unzip -l` lists it and `unzip -p NAME.othtc case.ini` prints an entry:

```
case.ini     manifest
inputs.txt   frame-indexed input and frame rate script
audio.txt    the audio events, when the capturing port records them
state.bin    the rows, one per calc
files/NAME   each file that a staging step serves
```

`inputs.txt` holds the buttons that each frame holds and the frame rates
that the game shows. Its `pad FRAME BUTTONS` lines hold raw pad buttons
by number from a frame on, such as `pad 530 7`, for a key
configuration's pad rows: the native backend reports each button as the
host's pad press on the frame that it goes down, and a retail port may
feed it to the original's pad read, as th07 and th08 do for the key
configuration. A capture records the pad lines of
its script, or in a live capture the pad buttons that the original read.
Its `key FRAME NAME` lines hold a keyboard key by its binding name from
a frame on, such as `key 600 i`, and `key FRAME none` releases it, for
the keys that a game reads outside its bindings, as th10's spell record
does for its unlock: the native backend reports the key as the host's
key press on the frame that it goes down, and a retail port feeds it to
the original's keyboard read. A capture records the key lines of its
script; a live capture records none.

`case.ini` holds the case format, the game and its version, the
capturing backend, the columns version, the frame and row counts and a
note. Its `[choices]` section holds the run's choices, such as th06's
difficulty and character, once rather than in every row, its
`[preconditions]` the staging steps in order, and `[start]` the start
values. `[backend]` holds the options that a run of the case takes,
which the harness checks: `clock`, `emulated` (the default, also when
it is missing) or `pinned`; `cycles`, the fixed cycles per millisecond
of a dosbox run's emulated CPU (100000 when it is missing); and
`patches`, the ids of the patches that the run loads, separated by
commas.

`audio.txt` holds what the game asked of its sound, one event per
line with its frame: a sound effect, or a music track to play, stop,
fade, pause or resume. It holds the requests, which a case makes with
music and sound off, never what plays. A replay with a port that records
audio compares the events with the case's, and an event that differs
counts as a row that differs; a case without `audio.txt` compares none.
`tools/harness audio CASE [RUN]` prints them, or their diff with a run.
Each line reads `FRAME KIND [ARG|TRACK]`, frames rising. KIND is
`effect` or `effect_stop` with ARG, the id of the effect that plays or
stops. The fades take ARG, their length in
frames: `fade` fades out, and `fade_in`, `fade_down` and `fade_up` fade
in from silence, down a step or back up. KIND is `play` with the
track's file name, lowercase and without its extension, such as
`th07_13b`. It is `stop`, `pause` or `resume` alone.

`state.bin` packs the rows into chunks that each decode on their own,
with a running hash that a replay checks on every row.

[case.h](../replay/harness/case.h) gives `case.ini` and the case
format, [script.h](../replay/harness/script.h) the script format of
`inputs.txt` and [state.h](../replay/harness/state.h) the layout of
`state.bin`, with its chunk size and the rows between checks. A HASH column
holds a value only on those check rows, every 60th; `tools/harness rows` shows
`-` on the others. A case
never holds screenshots or original game data.
