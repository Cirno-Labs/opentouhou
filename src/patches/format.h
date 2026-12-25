#pragma once

#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/hash/sha256.h"

// Parses the three files of the patch format. patches.ini indexes a patch
// server, patch.ini describes one patch, and files.txt lists the files of
// a patch with their hashes. A patch is the folder <name>/ holding them.

typedef ARRAY(const char *) PATCH_NAMES;

// Holds one section [<name>] of patches.ini.
typedef struct {
    const char *name;

    // Holds the title, or the name when the section has none.
    const char *title;

    // Holds the code of a language pack, or nullptr for any other patch.
    const char *language;

    // Holds the games that the patch has files for; empty means every game.
    PATCH_NAMES games;
} PATCH_LISTED;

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

// Holds one line of files.txt: "<sha256 hex> <size> <path>".
typedef struct {
    // Holds the SHA-256 of the file in hexadecimal.
    char sha256[SHA256_HEX_SIZE];

    // Holds the size of the file in bytes.
    uint64_t size;

    // Holds the path of the file below the patch folder.
    const char *path;
} PATCH_FILE_INFO;

typedef ARRAY(PATCH_FILE_INFO) PATCH_FILE_INFO_LIST;

// Returns whether name can be a name on disk: not empty, "." or "..", and
// without a control byte or one of / \ : * ? " < > |.
bool PatchFormat_IsSafeName(const char *name);

// Returns whether path is a valid file path of a patch: parts separated by
// '/', each a valid name.
bool PatchFormat_IsSafePath(const char *path);

// Returns whether names holds name.
bool PatchFormat_HasName(const PATCH_NAMES *names, const char *name);

// Parses patches.ini into *out, in byte order of the names. A section whose
// name is not valid fails. Everything comes from arena.
RESULT PatchFormat_ParseIndex(
    const char *text, size_t size, ARENA *arena, PATCH_LISTED **out,
    int32_t *count);

// Parses the patch.ini of the patch name, whose "needs", "games" and "fonts"
// are lists separated by spaces. An invalid name or path fails. Everything
// comes from arena.
RESULT PatchFormat_ParseManifest(
    const char *text, size_t size, const char *name, ARENA *arena,
    const PATCH_MANIFEST **out);

// Parses files.txt into out, skipping blank lines and lines that start with
// '#'. A malformed line or a repeated path fails with the line number.
// Everything comes from arena.
RESULT PatchFormat_ParseFiles(
    const char *text, size_t size, ARENA *arena, PATCH_FILE_INFO_LIST *out);

// Reads the file at path and parses it as PatchFormat_ParseManifest does.
RESULT PatchFormat_LoadManifest(
    const char *path, const char *name, ARENA *arena,
    const PATCH_MANIFEST **out);

// Reads the file at path and parses it as PatchFormat_ParseFiles does.
RESULT PatchFormat_LoadFiles(
    const char *path, ARENA *arena, PATCH_FILE_INFO_LIST *out);
