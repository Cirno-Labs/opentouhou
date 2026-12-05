#pragma once

// A fake th03/program.c for the scene tests: g_Program and fake_Assets,
// which g_Assets shows, for the test to fill, and a Program_Enter
// and Shell_RequestSaveSettings that only log. Shell_GetFiles and
// Shell_GetUserFiles return fake_ProgramFiles and fake_ProgramUserFiles.

#include "th03/assets/state.h"
#include "th03/program.h"

extern PROGRAM_ASSETS fake_Assets;
extern VFS *fake_ProgramFiles;
extern VFS *fake_ProgramUserFiles;
