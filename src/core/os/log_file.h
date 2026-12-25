#pragma once

#include "core/base/result.h"

// Keeps the log of a game in a file, o<game id>.log in the user folder;
// the log still writes to the standard error stream too. Only the SDL host
// opens the file.

// Closes the open log file, then opens the log file of game game_id in
// user_dir, replacing an earlier one, and copies each line to it. Lines
// logged before the file opens are not in it.
RESULT LogFile_Open(const char *user_dir, const char *game_id);

// Returns the path of the open log file, or nullptr when none is open.
const char *LogFile_GetPath(void);

// Stops the log from writing to the file and closes it.
void LogFile_Close(void);
