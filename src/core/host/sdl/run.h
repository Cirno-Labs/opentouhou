#pragma once

// Runs a game in the SDL host: the GAME_DESC that describes it, the SDL
// entry points, and g_SdlHost, which answers the game.

#include "core/args.h"
#include "core/base/result.h"
#include "core/host/table.h"
#include "core/ini.h"
#include "core/input.h"

#include <stdint.h>

// Describes a game to the host.

typedef struct {
    // Identifies the game in paths and settings, as in "th06".
    const char *id;

    // Sets the window title, in UTF-8.
    const char *title;

    // Names the game's version, as tools/shared/versioning.py gives it.
    const char *version;

    // Sets the width of the game's screen in pixels.
    int logical_width;

    // Sets the height of the game's screen in pixels.
    int logical_height;

    // Sets the game's input struct and actions. tick receives one input
    // struct per player, one after another.
    const INPUT_SCHEMA *input_schema;

    // Loads the game's own settings from the host's INI before init, or
    // nullptr for a game without settings.
    void (*load_settings)(const INI *ini);

    // Saves the game's own settings to the host's INI on request and after
    // shutdown, or nullptr for a game without settings.
    void (*save_settings)(INI *ini);

    // Names the files that the data folder must hold. A missing one stops
    // the start with a message. The first one marks the game's folder
    // inside a zip or an .hdi.
    const char *const *data_files;

    // The number of data files.
    int32_t data_file_count;

    // The game's own command-line options, parsed with the host's before
    // init, or nullptr.
    const ARG_TABLE *options;

    // Prepares the game. Called once, after the window exists.
    RESULT (*init)(void);

    // Advances the game by one 60 Hz step and draws it through core/gfx.
    // input points to input_schema->players input structs. Returns false
    // when the game wants to quit.
    bool (*tick)(const void *input);

    // Releases what init acquired. Called once, also when init failed.
    void (*shutdown)(void);
} GAME_DESC;

// Runs a game from the SDL main callbacks. A game's entry file forwards
// SDL_AppInit, SDL_AppEvent, SDL_AppIterate and SDL_AppQuit to the SdlHost_
// functions of the same names. Each SDL_HOST_STATUS has the value of the
// SDL_AppResult of the same meaning.

typedef union SDL_Event SDL_Event;

typedef enum {
    SDL_HOST_CONTINUE,
    SDL_HOST_SUCCESS,
    SDL_HOST_FAILURE,
} SDL_HOST_STATUS;

// Starts the program that runs desc, with the command line of argc and
// argv. desc must stay valid until SdlHost_Quit returns.
SDL_HOST_STATUS SdlHost_Init(const GAME_DESC *desc, int argc, char *argv[]);

// Handles one event of SDL.
SDL_HOST_STATUS SdlHost_Event(const SDL_Event *event);

// Runs one display frame.
SDL_HOST_STATUS SdlHost_Iterate(void);

// Shuts the game and the program down.
void SdlHost_Quit(void);

// Answers the game from the parts in core/host/sdl/. A game's entry selects
// it with Host_Use before SdlHost_Init.
extern const HOST g_SdlHost;
