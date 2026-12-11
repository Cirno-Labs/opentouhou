#pragma once

#include "core/base/result.h"
#include "core/vfs/types.h"

// Adds the fonts that a game opens by family name to the font registry
// (core/text/font_registry.h). The SDL host, the replay harness's native
// backend and the recorders use it.

// Mounts the zip of the game's built-in files, which the build makes from
// the files that the game lists in its meson.build, at the root of files,
// below every other source, so that game data and patches override it.
RESULT SdlHost_MountBuiltinFiles(VFS *files);

// Forgets every added font, as FontRegistry_Reset does, and adds the
// built-in fonts: the files below data/ that the game lists in its
// meson.build, if the meson option font packed them into the program.
RESULT SdlHost_ResetFonts(bool use_system);

// Adds each .ttf, .ttc, .otf and .otc file directly below dir in files, in
// byte order of their names, as a font, and each .bdf, .bmp and .rom file
// as a font file under its name. Logs a file that does not add as a warning
// and leaves it out. A missing dir adds nothing.
void SdlHost_AddFontDir(VFS *files, const char *dir);
