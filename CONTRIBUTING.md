# Contributing to opentouhou

This guide describes how to set up, test and send a change, and the
rules that every change follows.

## Design

The design is in the documents below. Read the ones that a change
touches before you make it.

- `docs/ARCHITECTURE.md`: platform and tooling, layers, program
  structure, determinism rules, the module map.
- `docs/TH06.md`: how th06 is structured and maps onto the design.
- `docs/TH07.md`: how th07 is structured and maps onto the design.
- `docs/TH08.md`: how th08 is structured and maps onto the design.
- `docs/TH09.md`: how th09 is structured and maps onto the design.
- `docs/TH095.md`: how th095 is structured and maps onto the design.
- `docs/TH11.md`: how th11 is structured and maps onto the design.
- `docs/BUILDING.md`: building, packaging, checks, tests.
- `docs/REPLAY.md`: the replay harness, its backends and its cases.
- `docs/TRANSLATIONS.md`: the translation files and the words for
  their parts.
- `docs/glossary.md`: the names of the concepts that games share.

The layer rules and the determinism rules in `docs/ARCHITECTURE.md`
bind every change; simulation code in particular must follow "Simulation
state and determinism" there.

Menus and screens stay row for row as in the original. A setting that
the original lacks goes into `config.ini`, not onto a screen. Sections
of the engine config that end in `_layout` may change only drawing.

## Setting up

Install the tools that "Requirements" in `docs/BUILDING.md` lists. Then
turn on the checks for your clone, once:

```sh
prek install
```

prek then checks every commit and its message.

## Testing

```sh
just build-linux    # build every game and othpatch
just test           # run the unit tests
just build-win      # cross-compile the Windows executables
prek -a             # run the checks on the whole tree
```

`docs/BUILDING.md` describes the other tests and builds.

- A change to the loader of a game data format loads every real file of
  that format before it merges; synthetic tests alone do not prove a
  loader.
- A change to code in `stg/` or `core/` that a released game uses runs
  that game's replay cases.
- A unit test case takes at most half a second of CPU time in a debug
  build, in C and in Python. `just test` fails, listing them, when one
  takes longer in its run and in the fastest of three runs after it.
  Time a case spends waiting, as on a sleep or a lock, is not counted.

## Sending a change

Send your change as a pull request on GitHub against `main`. CI runs the
checks, builds the change for Linux, Windows and macOS, and runs the
unit tests on each of them. A change that players notice adds an
entry under `## Unreleased` in the changelog of each program that it
affects.

## C style

Naming:

- Variables and struct members: `lower_snake_case`
- Global variables: `g_PascalCase`
- Module variables: `static m_PascalCase`
- Public functions: `Module_PascalCase()`
- Module prefixes are short (`Mem_`, `Str_`, `Array_`, `HashMap_`,
  ...); the name after the underscore is spelled out in full.
- Module functions: `static M_PascalCase()`
- Structs, enums, enum members, macros: `UPPER_SNAKE_CASE`
- A macro that only picks one of two functions by whether arguments
  follow, through `PICK_BY_ARGS` (core/base/utils.h), is named as a
  function, as `Str_Format`. Its header says which function each form
  calls. So is a macro that only formats with it and passes the text
  on, as `Anm_RenderTextFmt`.
- `M_` and `m_` names never leave their `.c` file (lint-enforced).

Rules:

- C23. `nullptr`, never `NULL`. `bool` is built in; do not include
  `<stdbool.h>`.
- Within a file: includes, the module comment, defines, module types,
  module variables, module functions, public functions.
- Braces always, K&R style. Merge nested `if`s into one condition.
- Compare integers and flags with `== 0` / `!= 0`; test bools as `x` /
  `!x`, never against `true` or `false`.
- `bool` states a fact. A function that can fail returns a result type
  instead, so the signature says which of the two it is.
- No `(void)unused;` statements.
- Unused parameters keep their names.
- Reset a global or module variable with `memset`, then assign its
  non-zero fields, never with a compound literal: MinGW builds the
  literal on the stack, and a large struct overflows it.
- An endless loop is `while (true)`, never `for (;;)` or `while (1)`.
- One declaration per statement: `int16_t x;` and `int16_t y;`, never
  `int16_t x, y;`.
- A quoted include names a file in `src/` from `src/`
  (`"core/vfs.h"`) and any other from the repository root
  (`"tests/test.h"`), never from the including file's directory.
- A directory includes only the layers that it may use
  (`tools/lint/check_layers` lists them).
- Pi is `MATH_PI`, `MATH_TWO_PI`, `MATH_HALF_PI` or `MATH_QUARTER_PI`,
  any other multiple `MATH_PI_RATIO(num, den)`, never a literal
  (lint-enforced).
- Comments are `//` only.
- In a header, a blank line comes before each commented function
  declaration, so that every documented function stands apart.
- clang-format formats everything; never hand-format against it.
- Scale images with FFmpeg's swscale and resample audio with its
  swresample, never with code of our own, unless matching a quirk of
  the original needs it or the own code is a deliberate improvement.

## Modules

- A module is one `.c` file and one `.h` file. The header holds the
  public API. Everything else is `static` in the `.c` file.
- Split a module into a directory only when it passes about 1500
  lines.
- Do not split a module that is one strategy behind an opaque API,
  such as a boss fight (`g_BossMima`), only for its length. Its parts
  would need shared private state; it stays one file however long.
- A module split into a directory keeps one public header named after
  it (`gui.h`) and one prefix. That header only includes the headers of
  its parts, which carry the declarations; other modules may include a
  part's header directly (`core/math/vec.h`). A directory of separate
  modules (`scenes/`) has no umbrella header. The library folders of
  `core` (`core/base/`, `core/io/`, `core/math/`) are directories of
  separate modules with bare prefixes (`Array_`, `Reader_`, `Vec3_`);
  each may have one header that includes them all.
- A directory inside a split module is a part of it with a compound
  prefix (`enemy/ecl/` exports `EnemyEcl_*`); the umbrella header need
  not include its headers.
- A file inside a module's directory is named for its job, never for
  the directory: `gui/state.c`, not `gui/gui.c`. The module's name sits
  only on the umbrella header beside the directory.
- A part of a split module may take a compound prefix after its file
  (`pmd/fm.c` exports `PmdFm_*`) when its API is a smaller module of
  its own. `PatchManager_` stays as it is.
- A folder of implementations (`archive/formats/`) holds only
  implementations of the module's contract. Helpers they share
  (`deflate`) sit beside the module's files.
- Each module uses one prefix: its own name. `background.h` exports
  `Background_*`, not `BackgroundScroll_*`. A part with a compound
  prefix counts as a module of its own here: `pmd/fm.h` exports only
  `PmdFm_*`, and `pmd/driver.h` none of them. A type with functions
  of its own may carry its own prefix in its module's header
  (`ArchiveEntry_` in `archive/read.h`, `GfxView_` in `gfx/draw.h`).
- A module that holds a fixed set of instances is a pool
  (`BulletPool_`), and a function on one of its instances takes the
  instance's prefix (`Bullet_IsLarge`); any other module that is one
  thing takes the singular (`Player_`); collections and settings may
  stay plural (`Settings_`). Two prefixes never differ only in number.
- Do not write the same module twice for different bosses, effects
  or scenes. Write one module and give it a strategy table per case,
  like `g_BossMima`, a `BOSS_OPPONENT`. Add a strategy table only when
  at least two existing cases need it, with only the fields they use.
- A module with a strategy per case keeps its runner and its strategy
  type in its own files (`bomb.c`, `bomb.h`). Each strategy is one file
  in a folder named after the module (`bomb/reimu.c`) and exports
  `g_<Module><Case>`. When the module also splits into parts past about
  1500 lines, its strategies move into a plural subfolder named after
  the contract (`archive/formats/`).
- A module's name appears once in its game: as `module.c` and
  `module.h` and, with strategies, the folder `module/`. A job that is
  not the module's gets a module named for that job, not
  `module_<job>.c`.
- A header with one function usually belongs in its caller or in a
  related module. Keep it only if several unrelated modules use it.
- No `private.h` files. A test reaches a module through its public
  header and swaps a neighbour by linking that neighbour's fake,
  `tests/<game>/fakes/<module>.c`, which defines the whole public API.
- Port a whole unit of the original at a time. Do not stitch together
  pieces of several units.
- Move code into `stg/` or `core/` only if the move makes the code
  clearly smaller.
- A new game copies a sibling game's small modules into its own
  folder instead of lifting them into `pc98/` or `pc98/zun/`. Code
  moves to a shared folder only when the move removes real weight.
- Each module of `src/pc98` and `src/stg` is a static library of its
  own (`pc98_zun_random_lib`; a module of several files, like `pmd/`,
  is one library). A module that uses another links that one's
  library. A game's `meson.build` links each shared library it uses,
  one per line; no umbrella library or dependency hands a game modules
  it does not name. `tools/lint/check_shared_modules` enforces this,
  and its `--table` prints which game uses which module. `src/midi`
  is one library, which its users link through `midi_dep`.
- Shared code never branches on the game that calls it. The game
  passes the difference in as a value, table or callback named for
  what it is (`PF_KEY_12`, not `PF_TH03`).
- Two modules never include each other, and a lower module never
  includes the one that drives it: a boss does not include the program,
  and gameplay does not include a scene. The one exception is a
  strategy table: it may include the module that runs it. The parts of
  one split module are one module here: a part's source may include
  another part's header, as long as the headers do not include each
  other.

## Names

- Names follow `docs/glossary.md`. A new term that more than one game
  needs goes into the glossary before code uses it.
- Function names contain a verb. Getters use `Get`:
  `Boss_GetDamage`, `FontAssets_GetGlyphLoader`.
  The random readers are exempt: `Random_U16` and
  `Random_F32InRange` say what they return.
- Use one word for one concept. If the type is `GAME_OVER_RESULT`, the
  field and the return value are also called `result`.
- Names inside a game do not repeat the game: `g_Settings`, not
  `g_Th02Settings`.
- A shared module is named after its format or behaviour (`bfnt`,
  `cdg`, `pi`, `pbg3`, `anm`). When two implementations of one job are
  each shared by different games, each carries its trait in its file
  name and its prefix (`sprite_sheet_mono.c` with `SpriteSheetMono_`,
  `sprite_sheet_planar.c` with `SpriteSheetPlanar_`), never a game
  number: tests and tools link several of them into one binary. A thtk
  format version (`anm_v2`) names one only when the behaviour matches
  too, not just the container. A first-game tag (`wait_th04`,
  `WaitTh04_`) only when no honest trait name exists. Names, folders
  and comments never list sets of games.
- Lifecycle functions come in pairs, and each type ends with the one
  verb its kind takes: `Begin` and `End` for a scene or a run; `Init`
  and `Shutdown` for a system; `Load` (or `Create`, when built empty)
  and `Free` for data; `Create` and `Destroy` for an object that owns
  other resources or callbacks; `Open` and `Close` for a handle on a
  file, archive, device or connection; `Hold` and `Drop` for a shared
  reference. An object its arena frees takes `Create` and no end verb.
- Name inputs and fields after what they do, never after a key:
  `unlock_start`, not `home`. Keys appear only in the default
  bindings.
- Use named enums for game states, not numbers: `STAGE_EXTRA`, not
  `stage == 5`.
- Each scene is its own module under `scenes/`, named after what it
  does, and exports its strategies as `g_Scene<Name>`, such as
  `g_SceneTitle` in `scenes/title.c`. A scene that opens over another,
  such as the pause menu over gameplay, is pushed over it. The game's
  `scene.c` holds its scenes and the edges between them, which the
  scene driver follows.

## State and data

- A module owns its state. Other modules change it only by calling
  the module. They read it, when they have a good reason to, only
  through a singleton view, `extern const T *const g_Name;` in the
  module's header, never through a getter that copies it.
- Each type has one owning module. Decide the owner once and keep it
  there.
- Tables are `static const` at file scope, not inside functions.
- Parameters that a function only reads are `const`.
- Export only what another module calls. A test alone is no reason to
  export something.
- Japanese text in source is written as literal UTF-8, not as `\x`
  escapes. Code that needs Shift-JIS converts it from UTF-8 at runtime
  with `Cp932_Encode`.

## Hooks

- All hooks go through `core/base/hook`. The module that raises an
  event publishes its name beside its API (`CHAIN_EVENT_CALC_END`) and
  calls `Hook_Call`; others `Hook_Subscribe` to the name. No per-game
  dispatchers and no per-event subscribe functions.
- Add a hook only when the code cannot run in the place that already
  calls it, such as the tick handler.

## Comments

Comments are an antipattern by default. Write one only for API
documentation in a public header, or where the code is tricky, and then
in plain words a newcomer would follow. A comment that restates the
code, summarizes a block, or explains ordinary control flow, ordering,
ownership or cleanup is one to delete. A comment describes the code as
it stands, never the change that produced it.

Write comments the way a reference manual is written. Open with a verb
saying what the thing does. Describe states and behavior, never an
invented actor such as "a reader that ..." or "a caller that ...". Use
the standard technical word whenever one exists: fatal, return, report
failure, error flag, position.

Keep the order linear, so that no sentence has to be read twice. Put the
main clause first and the reason after it. Name the place something
belongs instead of saying "here" or "there", and keep two contrasted
statements in the same shape.

Wrong:

    // Whether reading past the end of the file is the reader's own to
    // answer for. A reader that says nothing stops the game there.

Right:

    // Controls what happens when a read reaches past the end of the file.
    // By default, this is fatal because the plain reads return values and
    // have no way to report failure.

Code taken from a decompilation keeps none of its matching-era comments
(addresses, sizes, "as the original's", padding notes) unless they still
explain something about the code as it now is.

## Documents

Adding to a document is an antipattern by default, as a comment is.
Each document has one job, and a change touches it only when a fact
inside that job changes:

- `docs/ARCHITECTURE.md`: the structure and rules that bind every game.
- `docs/<GAME>.md`: what the original game is like, and the decisions
  that follow from it for more than one module.
- `docs/BUILDING.md`: building, packaging, checks and tests.
- `docs/REPLAY.md`: how the replay harness drives games and what a
  case holds.
- `docs/TRANSLATIONS.md`: the files of a translation and the words
  for their parts.
- `docs/glossary.md`: the name of each concept that games share.
- `docs/<program>/CHANGELOG.md`: the changes that players notice.
- `README.md`: what the project is, its status, and where to get it.
- `tools/packaging/<game>/o<game>_readme.txt`: what a player of the package
  needs: installing, the folders, the keys, the settings and othpatch.
  opentouhou.org shows it as the manual of the game: as of the newest
  release, except its opening paragraphs before the first heading, which
  it reads from `main`. A change there shows on the site at once, so
  they say only what the game is, never what a release can do.
- `CONTRIBUTING.md`: how to send a change, and the rules for every
  change.
- `AGENTS.md`: the rules that only agents follow.

What one module does, its quirks and its limits go in its public
header, not in a document. A fact lives in one place: before writing
it, find where it already is, and move or point to it instead of
copying it. A copy goes stale. The module comment of a header in
`src/` or `replay/` says what the module is and owns in two or three
lines (lint-enforced): a detail about one function, type or field goes
on its declaration.

Wrong: a section in a game's notes that describes how one module loads
its files.

Right: the header comment of that module, and one line in the game's
notes only if a fact about the original shapes several modules.

Documents describe the current state only: no "previously", no
superseded sections, no change notes. Git history holds the past. When
code and a document disagree, fix the one that is wrong in the same
change. Documents depend in the same direction as code:
`docs/ARCHITECTURE.md` never refers to a game or its notes; a game's
notes may refer to it.

## Prose

For commit messages, documentation and pull requests:

- ASD-STE100 Simplified Technical English: plain words, short sentences,
  one idea each, no flourishes.
- The first sentence says what changed or what the thing is.
- Stay high level: what changed and why it matters, not how it works.
- Give old behavior only where the reader needs it, in one "Before
  this, ..." sentence.
- To shorten, cut clauses and sentences. Do not compress.

## Changelogs

- A changelog entry says what a player notices, in one sentence that
  starts with `Added`, `Changed`, `Improved`, `Fixed` or `Removed`.
  `Improved` is for something that worked and now works better than in
  the original, such as smoother motion.
- Fixes or changes that share a cause go under one entry that ends with
  a colon, as a list of child entries indented by two spaces.
- Never list a fix of a change that no release has shipped. Correct
  the entry of that change instead.
- A port's first release matches the original, so a feature that the
  original has gets no `Added` entry. Only a feature that it lacks does.

## Commits

- Subject: `module-prefix: imperative description`, at most 50
  characters. The prefix names the module the change touches most,
  spelled as its path: `core/gfx`, `stg/anm`, `th06/player`, `docs`,
  `tools`. Two modules equally: `core+stg`. Never a change type (`feat`,
  `fix`, `chore`, ...).
- A blank line, then a body wrapped at 72 characters that says what and
  why without repeating the subject.
- No trailers (`Co-Authored-By`, `Signed-off-by`).
- One commit does one thing. Split a commit that does several.
- Every commit stands on its own: `prek -a` clean and `just test` green.
- A release commit has the prefix `release`, written by
  `tools/bump --commit` (see docs/BUILDING.md), and only a release
  commit sets a `version.txt` to a release version.
- The commit-msg hook (`tools/lint/check_commit_msg`) enforces the
  subject, wrapping, trailer and release rules.
