#pragma once

#include "core/base/result.h"
#include "core/vfs/types.h"

// Adds the fonts that a game opens by family name to the font registry
// (core/text/font_registry.h). The built-in fonts are the files below data/
// that a game lists in its meson.build, which the build packs into a zip in
// that game's programs; the meson option font chooses whether they carry
// them. Only the SDL host, the replay harness's native backend and the
// recorders, which run a game without it, use this.

// Mounts the zip of the game's built-in files, which the build makes from
// the files that the game lists in its meson.build, at the root of files,
// below every other source, so that game data and patches override it.
RESULT SdlHost_MountBuiltinFiles(VFS *files);

// Forgets every added font, as FontRegistry_Reset does, and adds the
// built-in fonts.
RESULT SdlHost_ResetFonts(bool use_system);

// Adds each .ttf, .ttc, .otf and .otc file directly below dir in files, in
// byte order of their names, as a font, and each .bdf, .bmp and .rom file
// as a font file under its name. Logs a file that does not add as a warning
// and leaves it out. A missing dir adds nothing.
void SdlHost_AddFontDir(VFS *files, const char *dir);
