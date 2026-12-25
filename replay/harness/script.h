#pragma once

#include "replay/harness/game.h"

#include "core/base/array.h"
#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

// Holds a frame-indexed input script, the inputs.txt of a case, whose
// format Script_Read gives.

typedef struct {
    uint32_t frame;
    uint32_t buttons;
} SCRIPT_INPUT;

// Holds the raw pad buttons held from frame on: bit N is button N.
typedef struct {
    uint32_t frame;
    uint32_t buttons;
} SCRIPT_PAD;

// Holds the keyboard key held from frame on, by its INPUT_BINDING code;
// 0 holds none.
typedef struct {
    uint32_t frame;
    uint16_t code;
} SCRIPT_KEY;

// Holds a displayed frame rate; available is false before the game's
// first measurement.
typedef struct {
    bool available;
    float rate;
} FPS;

typedef struct {
    uint32_t frame;
    FPS fps;
} SCRIPT_FPS;

typedef struct {
    uint32_t frame;
    uint32_t date;
} SCRIPT_DATE;

typedef struct {
    uint32_t frame;
    uint32_t key;
    uint64_t microseconds;
} SCRIPT_CLOCK;

// Gives the clock of a dosbox run: "emulated", or "pinned" to the native
// backend's frames. UNSET, from a script or case that does not say, runs
// as EMULATED.
typedef enum {
    BACKEND_CLOCK_UNSET,
    BACKEND_CLOCK_EMULATED,
    BACKEND_CLOCK_PINNED,
} BACKEND_CLOCK;

#define BACKEND_CYCLES_SIZE 11
#define BACKEND_MODS_SIZE 256

// Holds the backend options of a script's backend lines or of case.ini's
// [backend]. Keys: clock; cycles, the emulated CPU speed of a dosbox run
// as DOSBox-X's fixed cycles per millisecond, a positive decimal that
// the run otherwise takes from dosbox-x.conf (100000); and mods or
// patches, the patches that the run loads above the game's files, each
// with its dependencies: for mods the thcrap patches "<repo>/<patch>",
// for patches the ids of opentouhou patches, separated by commas. mods
// holds either key's ids. cycles and mods are "" when they are not set.
typedef struct {
    BACKEND_CLOCK clock;
    char cycles[BACKEND_CYCLES_SIZE];
    char mods[BACKEND_MODS_SIZE];
} BACKEND_OPTIONS;

typedef struct {
    // Gives the number of frames, or 0 when the script sets none.
    uint32_t frames;
    // Holds the script's description block, or nullptr when it has none.
    char *description;
    ARRAY(SCRIPT_INPUT) inputs;
    ARRAY(SCRIPT_PAD) pads;
    ARRAY(SCRIPT_KEY) keys;
    ARRAY(SCRIPT_FPS) fps;
    ARRAY(SCRIPT_DATE) dates;
    ARRAY(SCRIPT_CLOCK) clocks;
    ARRAY(START_VALUE) starts;
    BACKEND_OPTIONS backend_options;
} SCRIPT;

// Reads a script with game's bindings. On failure, leaves out unchanged.
//
// The lines of a script:
//
//     frames N            the run ends after frame N - 1; optional
//     input FRAME KEYS    holds KEYS from FRAME on; "none" releases all
//     pad FRAME BUTTONS   holds the raw pad BUTTONS from FRAME on, numbers
//                         0 to 31 separated by '+'; "none" releases all
//     key FRAME NAME      holds the keyboard key NAME from FRAME on, named
//                         as Input_BindingFromName names it, such as "i",
//                         "0" or "return"; "none" releases it
//     fps FRAME RATE      shows RATE from FRAME on; "none" shows nothing
//     date FRAME YYYY-MM-DD supplies the local calendar date from FRAME on;
//                         "none" leaves it unspecified
//     clock FRAME KEY US  supplies a clock sample for this frame and key;
//                         US is an unsigned 64-bit microsecond count
//     start NAME VALUE    sets the game's start field NAME to VALUE as the
//                         game starts its first run; a capture keeps it in
//                         case.ini's [start], not in inputs.txt
//     backend KEY VALUE   sets the backend option KEY (BACKEND_OPTIONS);
//                         a capture keeps it in case.ini's [backend], not
//                         in inputs.txt
//
// KEYS is a '+'-separated list of binding names. Frame 0 is the first
// presented frame. Clock pairs increase by frame and key; other
// frame-indexed line kinds increase strictly by frame. Each start field and
// backend option is set at most once. Blank lines and '#' comments are
// allowed. The script's leading '#' lines (and blank lines between them)
// are its description, kept verbatim and written back first.
RESULT Script_Read(READER *in, const HARNESS_GAME *game, SCRIPT *out);

// Cuts the next line off *text in place and returns it without its '#'
// comment, or returns nullptr after the last line. Scripts and screenshot
// lists share the format.
char *Script_NextLine(char **text);

// Sets the backend option key to value. Fails on an unknown key or value
// and on a key already set.
RESULT Script_SetBackendOption(
    BACKEND_OPTIONS *options, const char *key, const char *value);

// Gives the key and value of the index-th set option of options, or
// returns false past the last.
bool Script_GetBackendOption(
    const BACKEND_OPTIONS *options, size_t index, const char **key,
    const char **value);

// Writes script with game's bindings, in the line order of the format,
// without its start and backend lines.
void Script_Write(WRITER *out, const HARNESS_GAME *game, const SCRIPT *script);

// Releases the script's arrays and leaves it empty.
void Script_Free(SCRIPT *script);

// Returns the buttons held at frame.
uint32_t Script_Buttons(const SCRIPT *script, uint32_t frame);

// Returns the raw pad buttons held at frame, bit N for button N.
uint32_t Script_PadButtons(const SCRIPT *script, uint32_t frame);

// Returns the code of the keyboard key held at frame, or 0.
uint16_t Script_Key(const SCRIPT *script, uint32_t frame);

// Returns the rate shown at frame.
FPS Script_Fps(const SCRIPT *script, uint32_t frame);

// Returns YYYYMMDD, or zero before a date is supplied.
uint32_t Script_Date(const SCRIPT *script, uint32_t frame);

// Copies the exact frame/key sample, leaving out unchanged when absent.
// Clock samples are not held into later frames.
bool Script_Clock(
    const SCRIPT *script, uint32_t frame, uint32_t key, uint64_t *out);

// Borrows all clock samples of frame, ordered by key, or nullptr when empty.
const SCRIPT_CLOCK *Script_Clocks(
    const SCRIPT *script, uint32_t frame, size_t *count);

// Inserts a sample in frame/key order, replacing an existing pair.
void Script_RecordClock(
    SCRIPT *script, uint32_t frame, uint32_t key, uint64_t microseconds);

// Records calendar changes as YYYYMMDD; zero leaves the date unspecified.
void Script_RecordDate(SCRIPT *script, uint32_t frame, uint32_t date);

// Appends an input line when buttons differ from those held at frame.
// Frames must not decrease from one call to the next.
void Script_RecordButtons(SCRIPT *script, uint32_t frame, uint32_t buttons);

// Appends a pad line when buttons differ from the pad buttons held at
// frame. Frames must not decrease from one call to the next.
void Script_RecordPadButtons(SCRIPT *script, uint32_t frame, uint32_t buttons);

// Appends a key line when code differs from the key held at frame, 0 for
// none. Frames must not decrease from one call to the next.
void Script_RecordKey(SCRIPT *script, uint32_t frame, uint16_t code);

// Appends an fps line when fps differs from the rate shown at frame.
// Frames must not decrease from one call to the next.
void Script_RecordFps(SCRIPT *script, uint32_t frame, FPS fps);
