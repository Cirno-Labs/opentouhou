#pragma once

// A fake th01/program.c for the scene tests: fake_Assets, which g_Assets
// shows, for the test to fill, and an empty g_GameDesc. Shell_GetFiles
// returns fake_ProgramFiles and Shell_GetUserFiles fake_ProgramUserFiles,
// which a test sets when it loads the high scores.

#include "th01/assets/state.h"
#include "th01/program.h"

#include "core/vfs.h"

extern PROGRAM_ASSETS fake_Assets;
extern VFS *fake_ProgramFiles;
extern VFS *fake_ProgramUserFiles;
