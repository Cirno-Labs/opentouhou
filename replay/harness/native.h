#pragma once

#include "replay/harness/backend.h"

#include "core/host/sdl.h"

// Runs a native game, one built from this repository, under the driver,
// standing in for the SDL host with core/host/null.h.

typedef struct {
    PORT port;
    const GAME_DESC *game;
    // Lists paths in the game's data that a run hides, such as saves, so
    // that it starts without the player's. A staged file still shows.
    const char *const *private_paths;
    size_t private_count;
    // Changes the game's settings after Native_Main sets their defaults and
    // before the game starts, or nullptr.
    void (*configure)(void *context);
    // Fills in frame metadata (date, clock samples) that the game's own
    // input schema does not cover, right before each tick, or nullptr.
    void (*prepare_input)(void *context, DRIVER *driver, void *input);
    // Gives the port the driver before each tick, for the port to call
    // Driver_EndCalc after each calc of that tick.
    void (*hook)(void *context, DRIVER *driver);
    // Optional. Returns true while the game runs something that the
    // original runs as a loop inside one frame, such as th07's Phantasm
    // splash. The harness keeps ticking the game in the same frame, with
    // no input, until it returns false. The frame shows what the last of
    // those ticks draws, as the original's next present does.
    bool (*in_frame_loop)(void *context);
} NATIVE_PORT;

// Runs the command line of Run_Parse and returns the exit status: 0 when
// the run matches, 1 when it differs, 2 on an error. Starts the game with
// the staged files (Driver_MountStaged) over its data and user files, work/
// (Driver_MountWork) over its user files only, the patches of its mods
// (Driver_Mods) from patches_dir over its data and no sound, then runs one
// tick per frame without interpolation until Driver_Done. Each tick's
// input holds Driver_Buttons, the tick rate is Driver_Fps and the wall
// clock counts the frames' milliseconds, rounded up. The host's pad press
// (Host_GetPadPress) reports to a frame's first tick the lowest button of
// Driver_PadButtons that goes down in that frame, as a joystick button,
// and its key press (Host_GetKeyPress) the key of Driver_Key that goes
// down in that frame. A tick draws only when Driver_WantsDraw, and a
// headless run opens no video. Text uses the built-in fonts alone, never the
// system's, so that runs draw alike.
int Native_Main(const NATIVE_PORT *port, int argc, char **argv);

// Draws the frame under way after all when the run skips its draw, as a
// fast run does far from its shots. A port calls it after a calc whose
// game copies the screen at the end of the frame, as a pause menu does to
// show the paused game: the copy then holds this frame's screen, not a
// stale one.
void Native_DrawFrame(void);
