#pragma once

#include "patches/format.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/ini/types.h"
#include "core/io/locale.h"
#include "core/json/types.h"
#include "core/os/folders.h"

// Decides which installed patches of a patches folder load, in which
// order, and why.

typedef struct PATCH_SELECTION PATCH_SELECTION;

// Holds the player's choice of patches.
typedef struct {
    // Loads no patch when false.
    bool enabled;

    // Lists the names of disabled patches separated by commas, or nullptr.
    const char *disabled;

    // Holds the code of the chosen language pack, or nullptr or "" to pick
    // one from the locales. A code that matches no pack chooses none.
    const char *language;

    // Holds the preferred locales, most preferred first.
    const LOCALE *locales;
    int32_t locale_count;
} PATCH_CHOICE;

typedef enum {
    // A language pack that no installed patch needs.
    PATCH_ROLE_LANGUAGE,

    // A patch that another installed patch needs. It loads only when a
    // loaded patch needs it.
    PATCH_ROLE_LIBRARY,

    // Every other patch.
    PATCH_ROLE_MOD,
} PATCH_ROLE;

// Holds one installed patch.
typedef struct {
    // Holds the name of the patch, the name of its folder.
    const char *name;

    // Holds the title from patch.ini, or the name when patch.ini has none.
    const char *title;

    // Holds the folder of the patch, ending with '/'.
    const char *dir;

    // Holds patch.ini, or nullptr when it does not parse.
    const PATCH_MANIFEST *manifest;
    PATCH_ROLE role;
    bool load;

    // Holds the role and the reason, as the description gives them.
    const char *reason;

    // Holds the entry indices of the patches that patch.ini needs.
    const int32_t *dependencies;
    int32_t dependency_count;
} PATCH_ENTRY;

// Reads enabled, disabled and language from the [patches] section of ini into
// choice, leaving the locales as they are. The strings belong to ini. A value
// of enabled that is not a boolean is a warning.
void Patch_ReadChoice(const INI *ini, PATCH_CHOICE *choice);

// Creates and returns the patches folder that the games share in folders.
// Mem_Free releases *out, which is nullptr on failure.
RESULT Patch_GetDir(const FOLDERS *folders, char **out);

// Creates and returns the patches folder that the games of input's program
// folder use. Mem_Free releases *out, which is nullptr on failure.
RESULT Patch_FindDir(const FOLDERS_INPUT *input, char **out);

// Returns "language", "library" or "mod".
const char *Patch_GetRoleName(PATCH_ROLE role);

// Reads the JSON file at path, such as a patch's stringdefs.js, into a tree
// from allocator. Returns nullptr, with a log line, when the file does not read
// or parse.
JSON_VALUE *Patch_ReadJsonFile(const char *path, const ALLOCATOR *allocator);

// Selects the patches of dir for the game game_id, or for every game when
// game_id is nullptr. A nullptr choice enables every patch with no language
// code and no locale. A missing dir has no patches. Fails only when dir exists
// and cannot be listed.
//
// The chosen language pack loads first, then the mods, each patch after the
// patches that it needs. A patch does not load when it is disabled or not for
// the game. Nor does it load when a patch that it needs is missing or its
// needs form a loop.
RESULT Patch_Select(
    const char *dir, const char *game_id, const PATCH_CHOICE *choice,
    PATCH_SELECTION **out);

// Releases selection; nullptr does nothing.
void Patch_FreeSelection(PATCH_SELECTION *selection);

// Returns the installed patches, in byte order of the names. An index out of
// range is fatal.
int32_t Patch_GetEntryCount(const PATCH_SELECTION *selection);
const PATCH_ENTRY *Patch_GetEntry(
    const PATCH_SELECTION *selection, int32_t index);

// Returns the patches that load, in load order. An index out of range is
// fatal.
int32_t Patch_GetLoadCount(const PATCH_SELECTION *selection);
const PATCH_ENTRY *Patch_GetLoad(
    const PATCH_SELECTION *selection, int32_t index);

// Returns whether the language code matches no usable language pack.
bool Patch_IsLanguageMissing(const PATCH_SELECTION *selection);

// Returns the description of the selection as lines that end with '\n', which
// Mem_Free releases. It names dir and the language, then gives one line per
// installed patch and the load order:
//
// Patches in /home/user/.local/share/opentouhou/patches:
//   language: de ([patches] language = de)
//   load  de                               language
//   load  en                               library, needed by ...
//   skip  fr                               language, not chosen
//   skip  off                              disabled in [patches] disabled
// Load order: en, de
char *Patch_DescribeSelection(const PATCH_SELECTION *selection);
