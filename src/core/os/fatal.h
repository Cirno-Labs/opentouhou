#pragma once

#include <stddef.h>

// Shows the fatal errors of a game to the player in a message box. A
// release build on Windows has no console, so the log alone reaches no
// player.
//
// Only the SDL host calls Fatal_Install, and only the game programs link
// the SDL host, so the tests, the native backends and othpatch never show
// a box. A game program shows none either in a headless run: when
// $SDL_VIDEODRIVER is "offscreen" or "dummy", or when $CI is set and not
// empty. A box comes after the log line of its error and names the log
// file when one is open (LogFile_GetPath). It holds the thread
// of the main loop until the player closes it; the program then ends, so
// the box never changes the simulation.

// Returns whether a game program with these environment values shows
// message boxes. Each value is nullptr when its variable is not set.
bool Fatal_UsesBox(const char *video_driver, const char *ci);

// Decides from the environment whether game game_id shows message boxes.
// When it does, sets a fatal handler (Log_SetFatalHandler) that shows each
// fatal error as an internal error.
void Fatal_Install(const char *game_id);

// Shows text in a box that says that the game could not start. Does
// nothing when the boxes are off.
void Fatal_ShowStartupError(const char *text);

// The functions below write the text of a box into out, truncated to size
// bytes. When log_path is not nullptr, the text ends with a line that
// names the log file.

// Writes the text for a game data file that the data folder lacks. When
// macOS translocated the bundle, the text tells how to stop it for the
// bundle <program_name>.app.
void Fatal_FormatMissingData(
    char *out, size_t size, const char *file, const char *data_dir,
    const char *program_name, const char *log_path);

// Writes the text for a failed start with the failure's message.
void Fatal_FormatStartupError(
    char *out, size_t size, const char *message, const char *log_path);

// Writes the text for a fatal error that is not the player's to fix. file
// and line give the source position.
void Fatal_FormatInternalError(
    char *out, size_t size, const char *game_id, const char *message,
    const char *file, int line, const char *log_path);
