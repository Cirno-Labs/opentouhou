#pragma once

#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"

// Parses patch.ini, which describes one patch. A patch is the zip archive
// <name>.zip or the folder <name>/ with patch.ini at its top, in the folder
// of one game's patches.

typedef ARRAY(const char *) PATCH_NAMES;

// Holds patch.ini.
typedef struct {
    // Holds the title, or the name of the patch when patch.ini has none.
    const char *title;

    // Holds the version, or "" when patch.ini has none.
    const char *version;

    // Holds the code of a language pack, or nullptr for any other patch.
    const char *language;

    // Holds the names of the patches that the patch needs.
    PATCH_NAMES needs;

    // Holds the games that the patch has files for; empty means every game.
    PATCH_NAMES games;

    // Holds the font files of the patch, paths below the patch folder.
    PATCH_NAMES fonts;

    // Holds the path of the credits below the patch folder, or nullptr.
    const char *credits;
} PATCH_MANIFEST;

// Returns whether name can be a name on disk: not empty, "." or "..", and
// without a control byte or one of / \ : * ? " < > |.
bool PatchFormat_IsSafeName(const char *name);

// Returns whether path is a valid file path of a patch: parts separated by
// '/', each a valid name.
bool PatchFormat_IsSafePath(const char *path);

// Returns whether names holds name.
bool PatchFormat_HasName(const PATCH_NAMES *names, const char *name);

// Parses the patch.ini of the patch name, whose "needs", "games" and "fonts"
// are lists separated by spaces. An invalid name or path fails. Everything
// comes from arena.
RESULT PatchFormat_ParseManifest(
    const char *text, size_t size, const char *name, ARENA *arena,
    const PATCH_MANIFEST **out);

// Reads the file at path and parses it as PatchFormat_ParseManifest does.
RESULT PatchFormat_LoadManifest(
    const char *path, const char *name, ARENA *arena,
    const PATCH_MANIFEST **out);

// Reads the patch.ini at the root of the zip archive in reader, and parses
// it as PatchFormat_ParseManifest does. Takes ownership of the reader.
RESULT PatchFormat_ReadArchive(
    READER *reader, const char *name, ARENA *arena, const PATCH_MANIFEST **out);

// Reads the patch.ini of the patch name in game_dir, the folder of one
// game's patches: from <name>.zip when that file exists, else from the
// folder <name>/.
RESULT PatchFormat_LoadPatch(
    const char *game_dir, const char *name, ARENA *arena,
    const PATCH_MANIFEST **out);
