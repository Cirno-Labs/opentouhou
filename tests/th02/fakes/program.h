#pragma once

// A fake th02/program.c: Shell_GetFiles returns fake_ProgramFiles, which
// a test sets when it runs a scene's init.

#include "core/vfs/types.h"

extern VFS *fake_ProgramFiles;
