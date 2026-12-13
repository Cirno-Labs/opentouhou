#pragma once

// Gives a game's engine config the JSON text of a test, as the engine
// config file among the game's files would (core/engine_file.h).

#include "core/vfs/types.h"

// Calls load, a game's EngineConfig_Load, with files that hold only the
// engine config file, holding text.
void TestEngineFile_Load(void (*load)(VFS *files), const char *text);
