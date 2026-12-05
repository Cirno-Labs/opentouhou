#pragma once

// A fake th02/program.c: Shell_GetFiles returns fake_ProgramFiles and
// Shell_GetUserFiles fake_ProgramUserFiles. A test sets them when it loads
// a scene's assets into fake_Assets from fake_ProgramArena with
// fake_ProgramFont, or the high scores.

#include "th02/assets/state.h"
#include "th02/program.h"

#include "core/base/arena.h"
#include "core/vfs/types.h"

extern VFS *fake_ProgramFiles;
extern VFS *fake_ProgramUserFiles;
extern PROGRAM_ASSETS fake_Assets;
extern ARENA fake_ProgramArena;
extern TEXT_FONT fake_ProgramFont;
