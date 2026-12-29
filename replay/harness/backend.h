#pragma once

#include "replay/harness/audio_events.h"
#include "replay/harness/compare.h"
#include "replay/harness/script.h"

#include "core/args.h"
#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/gfx/draw.h"
#include "core/image.h"
#include "core/vfs/types.h"

// Defines what every backend shares: the command line of its program, the
// game's port and the driver. A backend, such as native.h, is the platform
// glue that runs a game and calls the driver at fixed points of each frame.

#define RUN_MAX_FILES ARG_LIST_MAX

typedef enum {
    RUN_CAPTURE,
    RUN_REPLAY,
} RUN_ROLE;

// Selects each listed frame, and every multiple of every when it is not 0.
// spec gives the --shots text that selected them, or nullptr.
typedef struct {
    ARRAY(uint32_t) frames;
    uint32_t every;
    const char *spec;
} SHOTS;

// Gives a file on disk that a capture stages at path among the game's
// files, in the normal form of core/vfs.
typedef struct {
    const char *file;
    const char *path;
} RUN_FILE;

// Holds the backend program's command line:
//
//     PROGRAM capture CASE --data DIR --out DIR (--script FILE | --live)
//         [--file FILE=PATH]... [--note TEXT] [--headless | --shots FRAMES]
//         [--pinned-clock] [--cycles N] [--mods IDS] [MODS]
//     PROGRAM replay CASE --data DIR --out DIR [--shots FRAMES]
//         [--against DIR] [--headless | --fast] [--pinned-clock]
//         [--cycles N] [MODS]
//     PROGRAM replay CASE --data DIR --out DIR --ring FILE
//         [--ring-out DIR] [--tolerance N] [--max-pairs N]
//         [--stop-at-first] [--cycles N] [MODS]
//
// MODS is [--patches DIR] [--thcrap DIR --thcrap-config FILE]: where the
// run finds the patches of its mods (Driver_Mods), and for a retail run
// the thcrap that loads them into the original game.
//
// FRAMES is a list such as 21345 or 0,100,every:300, or @FILE, a file of
// such items separated by commas or white space, with '#' comments.
typedef struct {
    RUN_ROLE role;
    // Gives the case file that a capture writes and a replay reads.
    const char *case_path;
    // Gives the deflate level of the written case; 0 for ZIP_LEVEL_BEST.
    int zip_level;
    // Gives the directory that the game loads from.
    const char *game_dir;
    // Receives state.bin, the screenshots and report.ini of a run, and
    // in work/ the files that the game writes.
    const char *out_dir;
    // Gives a capture's input script, which a live capture has none of.
    const char *script;
    // Lists a capture's files, which become its case's staging steps.
    RUN_FILE files[RUN_MAX_FILES];
    size_t file_count;
    // Gives a capture's note for the manifest.
    const char *note;
    // Gives the screenshots to compare with, or nullptr.
    const char *against_dir;
    SHOTS shots;
    // Draws nothing and takes no screenshots.
    bool headless;
    // Draws only the game's draw_frames frames before each screenshot.
    bool fast;
    // Lets a native run open the system's fonts, such as MS Gothic, as
    // the original does, in place of the built-in ones alone.
    bool system_fonts;
    // Makes a capture record the buttons that a person holds in place of
    // playing a script, until the game quits. A live run is not headless.
    bool live;
    // Pins the clock (Driver_IsClockPinned) of a capture whose script does
    // not set backend clock. A script or case that sets it otherwise
    // fails the run.
    bool pinned_clock;
    // Gives the cycles (BACKEND_OPTIONS) that the case or script sets, or
    // nullptr for one that sets none. The dosbox launcher runs the
    // emulator at them, and a run whose case or script sets others fails.
    const char *cycles;
    // Gives the mods (BACKEND_OPTIONS) of a capture whose script does not
    // set them, or nullptr. A script that sets others fails the run.
    const char *mods;
    // Gives the folder that holds the patches of the mods, as
    // <patches_dir>/<id>/, or nullptr. A run with mods needs it.
    const char *patches_dir;
    // Gives a retail run's thcrap folder and the thcrap run configuration
    // that lists the patches of the mods, which the launcher injects
    // thcrap with before the backend's DLL, or nullptr. A retail run with
    // mods needs them.
    const char *thcrap_dir;
    const char *thcrap_config;
    // Gives the file of the calcs that the original skipped as it loaded,
    // one line FRAME CALCS per frame with any, or nullptr. A native
    // replay runs those of each frame before its calc, as a lockstep
    // replay does with the other run's; any other replay writes the
    // calcs that it skipped there.
    const char *calcs_path;
    // Gives the file that a lockstep replay shares with another run of
    // the same case (replay/harness/frame_ring.h), or nullptr. A native run
    // compares every frame with the other's and keeps the pairs that
    // differ; any other run publishes its frames. With shots, both runs
    // hand over only the frames that shots selects.
    const char *ring_path;
    // Gives the directory of another run's screenshots, shots/FRAME.png,
    // such as the original's, or nullptr. A native replay compares the
    // frames of its shots with those as a lockstep replay compares them
    // with a live run's, and writes the same outputs.
    const char *stored_dir;
    // Receives, in shots/, the other run's frame of each pair that
    // differs, or nothing when nullptr.
    const char *ring_out_dir;
    // Gives the largest difference of one channel that a lockstep pair
    // takes as equal.
    uint8_t tolerance;
    // Gives the most pairs that a lockstep replay writes: the first that
    // differs, then the strongest, those with the largest difference of
    // one channel and then the most pixels. report.ini counts them all.
    // 0 writes every pair.
    uint32_t max_pairs;
    // Ends a lockstep replay at its first pair that differs.
    bool stop_at_first;
    // Writes each draw of frame dump_frame, which must draw, to draws.txt
    // in out_dir.
    bool dump_draws;
    uint32_t dump_frame;
} RUN;

// Gives a file that a run serves at path among the game's files from
// frame 0 on.
typedef struct {
    const char *path;
    const uint8_t *data;
    size_t size;
} STAGED_FILE;

// Holds what one game gives every backend. Each function takes context
// and reads or sets the running game's memory through it.
typedef struct {
    const HARNESS_GAME *game;
    void *context;
    // Writes one value per column, then per choice, of the game after a
    // completed calc.
    void (*sample)(void *context, uint32_t *row);
    // Returns whether the game rests at its main menu with no run going.
    bool (*idle)(void *context);
    // Sets the gameplay RNG, and any counter that the original's start-up
    // leaves to the machine, to the game's fixed state before the first
    // calc, or nullptr when the game's own start hook does.
    void (*seed)(void *context);
    // Requests a full repaint: the game draws its whole screen again over
    // its next frames, as after a scene change. nullptr when the game
    // always does.
    void (*request_full_repaint)(void *context);
    // Runs what the original does in the calcs that the other lockstep run
    // skipped before the next frame, as it loaded, which the port does at
    // once, or nullptr. Driver_StartFrame calls it before the frame's calc.
    void (*run_skipped_calcs)(void *context, uint32_t calcs);
    // Moves the audio events that the game asked for since the last call
    // into out, at most max, and returns their count, or nullptr when the
    // port records none. A calc's music changes come before its effects.
    size_t (*audio)(void *context, AUDIO_EVENT *out, size_t max);
    // Lists the files that every run serves beneath its case's, such as a
    // configuration with windowed play and no sound.
    const STAGED_FILE *files;
    size_t file_count;
} PORT;

// Drives a run frame by frame. A frame is one presentation of the game's
// outer loop; frame 0 is the first. Input applies before a frame's calcs,
// and the screenshot follows its presentation. A calc that restarts inside
// a frame keeps the frame's input and writes a row of its own.
typedef struct DRIVER DRIVER;

// Reads the command line of argc and argv, with program for messages.
// Strings come from argv or arena. Sets *help and prints the help to
// stdout when argv asks for it.
RESULT Run_Parse(
    const char *program, int argc, char *const argv[], ARENA *arena, RUN *out,
    bool *help);

// Reads the case of run, or for a capture its script and files, and opens
// its outputs. backend names the backend that runs, such as "native", for
// the manifest. Rejects a case of another game, game version or columns
// version, and a pinned_clock run whose case or script sets backend clock
// otherwise.
RESULT Driver_Open(
    const PORT *port, const RUN *run, const char *backend, DRIVER **out);

// Returns the files that the run serves and sets *count: the port's, then
// those of the staging steps in step order. Of two files of one path, the
// later one counts.
const STAGED_FILE *Driver_Staged(const DRIVER *driver, size_t *count);

// Mounts the files of Driver_Staged over vfs, read-only, above every
// source that a game mounts.
void Driver_MountStaged(const DRIVER *driver, VFS *vfs);

// Makes work/ of out_dir and mounts it over vfs, writable, above the
// staged files, so that it takes every write.
RESULT Driver_MountWork(DRIVER *driver, VFS *vfs);

// Returns whether a dosbox run's frames last as long as the native
// backend's and the game's work between them takes no emulated time: the
// case's or script's backend clock, or for a capture whose script does not
// set it, run's pinned_clock. The other backends ignore it.
bool Driver_IsClockPinned(const DRIVER *driver);

// Returns the mods (BACKEND_OPTIONS) of the case, or of a capture's script
// or run's mods, or "" for a run without mods. Driver_Open fails for a run
// with mods and no patches_dir.
const char *Driver_Mods(const DRIVER *driver);

// Returns the start values of the case, or of a capture's script, and sets
// *count. The port applies them as the game starts its first run.
const START_VALUE *Driver_Starts(const DRIVER *driver, size_t *count);

// Returns the buttons of the current frame: the script's, or in a live
// capture held, the buttons that a person holds.
uint32_t Driver_Buttons(DRIVER *driver, uint32_t held);

// Returns the raw pad buttons of the current frame, bit N for button N:
// the script's, or in a live capture held, which the capture records as
// the frame's.
uint32_t Driver_PadButtons(DRIVER *driver, uint32_t held);

// Returns the code of the keyboard key that the script holds on the
// current frame, as INPUT_BINDING gives it, or 0. A live capture has none.
uint16_t Driver_Key(const DRIVER *driver);

// Returns the frame rate to show, which the backend measures on the frame
// clock. A capture records measured and returns it; a replay returns the
// recorded rate.
FPS Driver_Fps(DRIVER *driver, FPS measured);

// Records the local date as YYYYMMDD. A capture uses the scripted date
// when supplied, otherwise measured; a replay returns the recorded date,
// or zero when none was recorded.
uint32_t Driver_Date(DRIVER *driver, uint32_t measured);

// Records an external clock sample during capture; replay leaves it unchanged.
void Driver_RecordClock(DRIVER *driver, uint32_t key, uint64_t microseconds);

// Copies a clock sample for the current frame, leaving out unchanged if absent.
// A capture reads its measured samples; replay reads only the case's samples.
bool Driver_Clock(const DRIVER *driver, uint32_t key, uint64_t *out);

// Borrows the current frame's clock samples, or nullptr when empty.
const SCRIPT_CLOCK *Driver_Clocks(const DRIVER *driver, size_t *count);

// Starts the current frame, before its calc. A comparing lockstep run
// receives the other run's frame here and hands the calcs that the other
// run skipped before it to the port's run_skipped_calcs, as a native
// replay with calcs_path does with the frame's calcs there.
RESULT Driver_StartFrame(DRIVER *driver);

// Counts a calc that the run skipped, as the game loaded: a lockstep run
// hands the count to the other run with its next frame, and a replay with
// calcs_path writes it as the current frame's.
void Driver_SkipCalc(DRIVER *driver);

// Samples, writes and compares the game's row and audio events after a
// completed calc.
void Driver_EndCalc(DRIVER *driver);

// Returns whether the current frame has a screenshot. A lockstep run hands
// over every frame, or those that its shots select.
bool Driver_WantsShot(const DRIVER *driver);

// Returns whether the current frame draws: never when headless, always
// when live or in a full lockstep run. Other runs stop drawing after their
// last requested screenshot, or keep drawing without a finite shot list.
// A fast replay draws only within the game's draw_frames before a shot.
bool Driver_WantsDraw(const DRIVER *driver);

// Points out at the memory that the current frame's screen goes into
// when Driver_WantsShot is true: the next slot of the ring in a lockstep
// run that hands its frames over, which Driver_EndFrame then publishes
// without a copy. Leaves out empty in any other run, and when the other
// run has ended, which ends this one.
RESULT Driver_ReserveScreen(DRIVER *driver, IMAGE *out);

// Ends the current frame after its presentation. screen holds the
// logical screen when Driver_WantsShot is true, else nullptr. In a fast
// run, requests a full repaint of the port when the next frame starts the
// draw_frames before a screenshot.
RESULT Driver_EndFrame(DRIVER *driver, const IMAGE *screen);

// Returns the path of draws.txt in out_dir when the current frame is the
// run's dump_frame, else nullptr.
const char *Driver_DrawDumpPath(DRIVER *driver);

// Keeps what view pairing could not do in a run that drew, for
// report.ini.
void Driver_SetPairStats(DRIVER *driver, GFX_PAIR_STATS stats);

// Returns whether the run is over. A replay ends after the frames of
// case.ini. A capture ends after the script's frames or, when it sets
// none, on the first idle frame after its last input. A live capture ends
// only when the game quits.
bool Driver_Done(const DRIVER *driver);

// Destroys driver. After a completed run, compares the screenshots with
// against_dir and writes the outputs and report.ini. A failed replay, such
// as one whose game quit early, still writes its rows and report.ini for
// the calcs it ran; a failed capture writes nothing. Sets *differs when a row,
// a choice, an audio event or a screenshot differs; a difference is not a
// failure.
RESULT Driver_Close(DRIVER *driver, bool completed, bool *differs);
