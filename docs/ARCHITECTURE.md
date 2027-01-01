# Architecture

This document is the skeleton: the platform and tooling, the layers, the
program structure and the rules every change follows. Each module's
public header describes the module itself.

## Goals

- One native executable per game, needing only the original game data.
- Linux, Windows and macOS, and the web later. No x86-only code.
- Replays recorded with the original games play back exactly.
- Game logic at a fixed 60 Hz, rendering at any refresh rate.
- Everything thcrap does, native and optional.

## Platform and tooling

- **SDL3** for the window, OpenGL context, events, input, native audio device,
  paths, processes and the main loop. **SDL3_ttf** for text layout and
  **FreeType** for GDI glyph rasterization. **libjpeg-turbo** for JPEG
  decoding and **FFmpeg** for the other image and audio codecs. OpenGL
  3.3 core, OpenGL ES 3.0 and WebGL 2 share one set of `.glsl` shaders,
  compiled by the driver at startup.
- **AudioWorklet** for browser audio output, fed by a mixer thread through
  shared memory so rendering does not interrupt playback.
- **C23**, **Meson**, one static library per shared module and one
  executable per game. Dependencies are built from source, statically,
  in Docker images per target: a base image with what every program
  links, and one image per set of programs on top of it with only the
  libraries of that set. clang-format formats, prek runs the checks.
  [BUILDING.md](BUILDING.md) has the details.
- Platform code lives in a module's `backend_<platform>.c`, with browser
  JavaScript beside it, and in
  a program's entry point, `main_<platform>.c`. Meson picks one platform
  per build. Public headers never include platform
  headers. Only `core` uses SDL, and the entry file of each game, which
  includes only `SDL_main.h`.
- The web build ships later but constrains the design now: the main
  loop returns to the browser every frame, threads are optional, and
  files live in browser storage.

## Layers

```
src/core/      every game: platform, rendering, audio, input, text,
               files, maths, the scene driver, and the host that runs
               a game
src/midi/      MIDI songs and the synths that play them
src/stg/       what the shooting games share beyond core
src/pc98/      PC-98 audio chips, music formats, driver playback and
               the scene stack
src/thXX/      one directory per game
src/patches/   the patches: install, update, choose, and lay them
               over a game's files as its mods
src/othpatch/  the patch downloader and updater, a program on core
```

An arrow points from a layer to one it depends on:

```mermaid
graph BT
  midi --> core
  stg --> core
  stg --> midi
  pc98 --> core
  pc98 --> midi
  thXX --> stg
  thXX --> pc98
  thXX --> midi
  thXX --> core
  patches --> core
  patches -. mod loader .-> stg
  othpatch --> patches
  othpatch --> core
```

- `core` has no game concepts and holds no program code.
- Games never depend on each other. othpatch does not use `core/host`.
- The mod loader in `patches` defines `Mods_Open` of `core/mods.h`.
  No other directory under `src/` names thcrap or patches.
- Code moves into `stg` when a second game needs it, not before.
- Game-specific audio controls and balance settings belong to the
  game, not to `pc98`.
- `tools/lint/check_layers` enforces this: each directory includes only
  the headers of its own layer and its dependencies. Code includes
  `core/host.h`, from `src/`.

Inside a layer, each module has one public header that other modules
include: `src/core/vfs.h`. Its code is one source file beside the
header (`src/stg/random.c`) or a directory of the same name
(`src/core/vfs/`). A module made of independent parts has one header
per part in its directory (`src/core/gfx/draw.h`), and its public
header only includes them (`src/core/gfx.h`). A layer can keep a
group of related modules together in one folder.

## Program structure

Each game owns its entry point: one entry file defines SDL3's main
callbacks, selects the SDL host with `Host_Use(&g_SdlHost)` and forwards
each callback to `core/host/sdl`. `core/host/sdl/run` owns the main
loop and drives the game through one table that the game passes to it:

```c
typedef struct {
    const char *id;            // "thXX"
    const char *title;         // window title
    const char *version;       // the game's version
    int logical_width;         // 640
    int logical_height;        // 480
    const INPUT_SCHEMA *input_schema;
    // Load and save the game's own settings, with core's.
    void (*load_settings)(const INI *ini);
    void (*save_settings)(INI *ini);
    // The files that the data folder must hold, checked before the
    // window opens.
    const char *const *data_files;
    int32_t data_file_count;
    RESULT (*init)(void);
    // One 60 Hz step: advance the game and draw it.
    bool (*tick)(const void *input);
    void (*shutdown)(void);
} GAME_DESC;
```

Before init, the host mounts the files that `Mods_Open` of
`core/mods.h` returns for the game's id above the game's data. The game
sees only the result: original file names, and its engine config in
`opentouhou/engine_config.json` (`core/engine_file`).

A **tick** is one 60 Hz step of the game. A **display frame** is one
image on screen. Each display frame reads the input devices, runs as
many ticks as the clock allows, and shows the last tick in the window.

A game reaches state that is not part of its simulation, such as its
input bindings and the window mode, through the `Host_` calls of
`core/host.h`, which go to the `HOST` table that the program selected:
the SDL host in a game, the null host or a fake in the tests and the
replays. It reads values that the host took before the ticks of the
display frame, and it asks for changes. The host queues the requests and
applies them after the tick that made them, so that this state never
changes during a tick.

An input schema can declare clock fields, each filled with a wall clock
reading, in microseconds, by role: the display frame's own clock, or the
host's start origin. The SDL host writes them into the sampled input once
per display frame, before the ticks; the game only reads them. The
replay harness records these values and supplies them during playback.

`tick` updates the game and draws it in one call, because the originals
interleave the two and some of their drawing code changes state.
Drawing runs in call order into a logical screen of the game's size, and
every tick draws, also the ticks that a display frame runs to catch up.
To show a tick, the renderer draws it again at window resolution, with
each quad and view that has an id blended toward the tick before, so
that motion is smooth at any refresh rate. A setting turns this off; the
display frame then shows the last tick's logical screen, scaled.

### Scenes

A game is a stack of scenes, such as the title, gameplay, pause and the
ending, which `core/scene` runs for every game. A scene tells the driver
what happened with `Scene_Notify`. The game's table of edges says where
that leads: a switch to a scene, a push of one, or a pop. An event with
no edge is ignored, as the originals ignore it.

- A push or a pop applies at once and is looked up in the edges of the
  top scene. A pushed scene, such as pause over gameplay or the options
  over the title, starts at once; every scene on the stack updates, the
  top one first, and draws, the bottom one first, as the originals order
  them. Popping the last scene quits.
- A switch replaces every open scene at the start of the next update,
  where the originals switch, and is looked up in the edges of the bottom
  scene. A scene learns why it begins or ends from the event: gameplay
  begins again as the next stage, after a continue or as a retry, and
  the title opens its replay menu after a replay. An event may carry a
  payload for the scene it opens; the driver copies it and shows the
  copy to that scene's begin.
- What a scene does as it begins or ends, such as throwing away the
  replay being recorded, is code in that scene. Each scene is a
  `SCENE_STRATEGY` of init, begin, update, draw and end, which
  `stg/scene_strategy` runs on the chain; begin learns the scene it came
  from and end the scene that comes next.
- Gameplay notifies the driver itself, at the point where the original
  switched. The driver is a service like the chain; a module that calls
  it does not depend on the scenes.

`pc98/scene_strategy` runs the scenes of the PC-98 games the same way,
with no draw and no priorities: a scene draws as it updates, and a
switch applies once the tick's updates return. Only the top scene
updates, and the scene that a pop uncovers updates in the same tick, so
a pushed scene holds the ones under it without them checking for it.

## Simulation state and determinism

These rules apply to every line of code `tick` reaches. How a game
stores its state is the game's own decision.

- The simulation reads only its own state, the input it was given and
  the data files it loaded. It may call `core/math` and other pure
  functions, and post events (sounds, music changes) that it never reads
  back.
- It never reads the clock, the file system after loading, audio or
  window state, or anything another thread writes. A value such as a
  measured frame rate comes from the host as a per-tick value that
  replays record.

### Floating point

The simulation reproduces the original's floating-point results bit for
bit.

- Every build uses `-ffp-contract=off`, no `-ffast-math`, and SSE2 on
  x86, so every platform computes the same thing.
- Simulation code calls only replay-exact maths from `core/math`, never
  the C library's.
- A refactor of simulation code never reorders float operations.

Each game's notes say what replay-exact means for its executable.

### RNG

Gameplay randomness comes from the game's own generator, which is never
seeded from the clock during play. Other randomness uses a separate
generator.

## Modules

```
core/base     types, asserts, logging, allocators, containers,
              strings, packed colors, event hooks
core/args     command-line options
core/hash     CRC-32, SHA-1 and SHA-256
core/io       readers and writers, files, paths, the locale, processes
core/ini      the INI format our settings are stored in
core/vfs      the file namespace the games load from
core/archive  one interface over archive formats, zip
core/json     JSON5 parsing, lookups, indexes, building, merging
core/math     vectors, matrices, replay-exact primitives
core/image    image decoding, encoding and conversion
core/gfx      rendering
core/text     fonts by family name, layout, text to texture, font
              ROMs
core/audio    device, mixer, sources, DSP
core/config   our settings
core/engine_file
              the engine config file: options and replaced text
core/input    devices, bindings, per-player input for each tick
core/net      UDP datagrams to one peer
core/os       folder rules, the log file, fatal error boxes
core/scene    the scene driver
core/host     the HOST table of what a game asks of its host, the
              null host, and the SDL host: the GAME_DESC driver and
              main loop (run), the built-in fonts, and the game's
              files, settings, input, window and clock
midi/song     MIDI songs: events in ticks and their tempo map
midi/smf      Standard MIDI Files, read into MIDI songs
midi/mmd      th02's MMD songs, read into MIDI songs
midi/player   plays a MIDI song on a synth into a live bus of
              core/audio
midi/synth    the synth the [midi] settings pick: SoundFont, SC-88
              or system MIDI out
midi/sf2      the SoundFont 2 synth
midi/sc88     the Roland SC-88 and SC-88Pro, emulated from the user's
              ROMs
midi/system   system MIDI out on Windows, macOS, Linux and the web
midi/session  a game's MIDI music: a player on the chosen synth,
              opened on first use
pc98/opna     YM2608 register, timer and sample synthesis
pc98/dc_filter
              the DC-blocking filter on the PC-98 sound output
pc98/mdrv     MDRV data readers and the MDRV98 driver on one OPNA
pc98/pmd      PMD 4.8 songs, EFC effects and OPN driver playback
pc98/midi_override
              mods' MIDI songs in place of th01-th05's FM songs
pc98/scene_strategy
              how a scene of a PC-98 game runs
pc98/vsync    the 24 kHz-mode VSync cadence on the host clock
pc98/present  the graphics layer under the text layer, drawn to the
              screen
pc98/translator
              a translation's images pasted onto Pi pictures,
              BFNT sprites and CDG sprites
pc98/zun      master.lib and ZUN code the games share: 16-bit math,
              random numbers and the ring of their bytes, Pi images,
              BFNT sprites, PF archives, the logo, the palette and its
              fades, the menu
```

Dependencies inside `core` go down this list, except that `gfx` and
`text` use `image`. `core/os` uses `core/base` and `core/io`, `core/scene` uses
`core/base`, and `core/host` uses everything.

Two rules hold across modules:

- Every file format is parsed field by field through a `READER`, never
  by copying bytes into a struct.
- Text is UTF-8 everywhere. Shift-JIS exists only when original data is
  read or original-format files are written.

`stg` holds what the shooting games share: the task chain, how a scene
runs on it, the frame timer, ZUN's LZSS coder, the PBG3 and PBG4 archive
formats, the random number generator, angle arithmetic, the wave file
check, the replay files kept for playback, the text font, the
translator notes shown over the screen and the MSG
dialogue reader. Each
`src/thXX/` holds the rest of its game: the `GAME_DESC`, the scenes, the
rules and tables, the features, and its script engines, such as ANM and
ECL.

## Data, saves and config

- A game reads and writes every file through the two VFS of its host,
  `Host_GetFiles` and `Host_GetUserFiles`: its data files, read-only,
  and its user files.
- Original data is read from the data directory and never written.
- Scores and replays are saved in the original format, in the user
  directory.
- Our settings live in one INI file per game in the user directory.
- Each game's text is the `STRINGS` list of `src/thNN/strings.h`, in
  the code; a mod's `strings.toml` replaces the keys it has (see
  [Translations](#translations)).

### MIDI music

th02 and th06-th09 can play their MIDI music, picked by `music = midi`
in the `[game]` section of `config.ini` or, where the original had one,
the options menu. The `[midi]` section chooses the synth:

| Key         | Values                                  | Default     |
|-------------|-----------------------------------------|-------------|
| `synth`     | `soundfont`, `sc88`, `sc88pro`, `system` | `soundfont` |
| `soundfont` | path of an SF2 file, or empty           | empty       |
| `roms`      | folder of the user's SC-88 or SC-88Pro ROMs | empty   |
| `port`      | name of a system MIDI out port, or empty | empty      |

An empty `soundfont` plays GeneralUser GS from the `gugs` patch, which
`othpatch gugs` installs, and an empty `port` the first port. A synth
that fails to open logs one warning, and the game plays its FM or wave
music instead.
The ROMs and the SoundFont never ship with the port.

In th06-th09, a mod's `midi/<name>.mid` replaces the song whose wave
track is `<name>`, in MIDI mode. th01 and th03-th05 have no MIDI songs
of their own: with `music = midi`, a mod's `midi/<name>.mid` plays in
place of the FM song file `<name>`, and the other songs stay on FM. In
th02 it replaces the MMD song of the same name.

## Translations

A translation is a set of TOML files among a game's files, which a
mod ships; [TRANSLATIONS.md](TRANSLATIONS.md) describes them and the
words for their parts. `core/text/translation` reads them for every
game: one section per original data file, from a text file named after
it, plus `strings.toml` for the game's own text, whose keys are the ids
of `src/thNN/strings.h`. `pc98/translator/image` pastes the PNG named
after a data file's path onto the picture of a PC-98 game. The program
carries no copy: its text has defaults in the code (see
[Data, saves and config](#data-saves-and-config)). Loaders do not read
translations: they read the original files only.

A game works through its translation in three steps:

1. It reads every copy of the files with `Translation_Load`.
2. `Strings_Load` replaces the defaults of the game's strings with the
   copies of `strings.toml`, the highest copy winning. This has to happen
   before any loader runs, because loaders copy strings into their
   assets.
3. After the asset block, `Translator_Apply` edits the loaded assets
   with every other section. Each of th01 to th05 has its own; th01's
   only pastes images onto its pictures. A game that translates only
   its strings stops at step 2, and warns about every other section.

A game's translator lives in `src/thNN/assets/translator/`, with one
source file per kind of data file, such as dialogue scripts or the
music room comments. Each of these files takes the sections of its data
files, finds the unit that each edit names in the structure that the
loader built, and edits that structure. The dialogue translator, for
example, finds the box and line that an edit's key names in the loaded
dialogue and replaces the text of that line. A translator may call a
loader's helper to redo work that loading did on the original text,
such as laying a cutscene's text out in boxes.

A bad edit never stops the game. An edit whose key the data file does
not have, or a file for a data file that the game never opens, is
skipped with a warning that names the file and line of the
translation.

## Features

Every change to an original game's behavior is a named feature with a
default:

- **fix:** does not change gameplay. On by default.
- **gameplay:** changes what happens in play. Off by default, recorded
  in replays, and it disables original-format replay saving.
- **presentation:** changes only what is shown. Off by default.

## Testing

Unit tests cover every layer, othpatch, the replay tools and the
Python tools, and run in CI.

### Replay tests

Replay tests check that a game does what its original did, tick for
tick. They run locally against the developer's own game data, so
neither the cases nor the data are in this repository or in CI.

A case is one file: a manifest naming the game and its staged files, the
frame-indexed input, and one row of the game's state values per calc,
with a running hash of every row. The replay
harness ([REPLAY.md](REPLAY.md)) captures a case on one backend, such as
the original executable, and replays it on another, such as the port,
and reports the first calc where a value differs.
