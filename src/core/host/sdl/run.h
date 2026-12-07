#pragma once

// Runs a game in the SDL host: the GAME_DESC that describes it, the SDL
// entry points, which set up the other parts of core/host/sdl, tick the
// game and draw each display frame, and g_SdlHost, which answers the game
// from those parts.

#include "core/base/result.h"
#include "core/host/table.h"
#include "core/ini.h"
#include "core/input.h"
#include "core/patch/stack.h"

#include <stdint.h>

// Describes a game to the host and runs its main loop: window, config,
// input and patches set up once, then ticks and draws delegated to the
// game's own callbacks.

typedef struct {
    // Identifies the game in paths and settings, as in "th06".
    const char *id;
    // Sets the window title, in UTF-8.
    const char *title;
    // Names the game's version, as tools/shared/versioning.py gives it.
    const char *version;
    // Sets the size of the game's screen in pixels.
    int logical_width;
    int logical_height;
    // Sets the game's input struct and actions. the SDL host creates the
    // INPUT_STATE from it and passes tick a buffer of schema->size *
    // schema->players bytes, one player's input after another.
    const INPUT_SCHEMA *input_schema;
    // Load the game's own settings from the SDL host's INI and save them to
    // it. the SDL host loads them before init and saves them on request and
    // after shutdown. Both are nullptr for a game without settings.
    void (*load_settings)(const INI *ini);
    void (*save_settings)(INI *ini);
    // Describes the game to thcrap patches. the SDL host opens the patch stack
    // from it before init. nullptr for a game that takes no patches.
    const PATCH_GAME *patch_game;
    // Names the files that the data folder must hold, and their number.
    // the SDL host looks for them before it opens the window, as Vfs_Open
    // finds files. A missing file stops the start with a message that
    // names it and the data folder. The first one marks the game's folder
    // inside a zip or an .hdi.
    const char *const *data_files;
    int32_t data_file_count;
    // Prepares the game. Called once, after the window exists.
    RESULT (*init)(void);
    // Advances the game by one 60 Hz step and draws it through core/gfx.
    // the SDL host starts and finishes the tick's drawing around the call.
    // input points to input_schema->players input structs. Returns false
    // when the game wants to quit.
    bool (*tick)(const void *input);
    // Releases what init acquired. Called once, also when init failed.
    void (*shutdown)(void);
} GAME_DESC;

// Runs a game from the SDL main callbacks. The entry file of each game
// defines SDL_MAIN_USE_CALLBACKS, includes <SDL3/SDL_main.h> and forwards
// SDL_AppInit, SDL_AppEvent, SDL_AppIterate and SDL_AppQuit to SdlHost_Init,
// SdlHost_Event, SdlHost_Iterate and SdlHost_Quit. Each SDL_HOST_STATUS has the
// value of the SDL_AppResult of the same meaning, so a cast converts it.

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
