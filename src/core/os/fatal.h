#pragma once

#include <stddef.h>

// Shows the fatal errors of a game to the player in a message box, since a
// release build on Windows has no console. Only the SDL host installs it.

// Returns whether a game program with these environment values shows
// message boxes, which a headless run does not. Each value is nullptr when
// its variable is not set.
bool Fatal_UsesBox(const char *video_driver, const char *ci);

// Decides from the environment whether game game_id shows message boxes.
// When it does, sets a fatal handler that shows each fatal error in a box,
// after its log line, and ends the program once the player closes it.
void Fatal_Install(const char *game_id);

// Shows text in a box that says that the game could not start. Does
// nothing when the boxes are off.
void Fatal_ShowStartupError(const char *text);

// The functions below write the text of a box into out, truncated to size
// bytes. When log_path is not nullptr, the text ends with a line that
// names the log file.

// Writes the text for a game data file that the data folder lacks.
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
