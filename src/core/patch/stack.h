#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"
#include "core/json/types.h"
#include "core/patch/select.h"
#include "core/vfs/types.h"

// Opens the thcrap patches of a patches folder in the order in which they
// apply. The folder has the layout of thcrap's repos/ folder: one
// directory per repository, and in it one directory per patch with its
// patch.js, so that a patch is <folder>/<repo>/<patch>/ and has the id
// "<repo>/<patch>".
//
// core/patch/select.h decides which patches load and their order.
//
// The stack then reads the files of its patches. A game path maps to a
// file in the game directory of each patch as the stack's PATCH_LAYOUT
// says. A later patch beats an earlier one, and in each patch the
// build-specific name beats the plain one, as in thcrap.
//
// File names in a patch are case-insensitive. In each patch, a file has a
// build-specific name with the game's build after the first part of its
// name: "msg1.v1.02h.dat" for "msg1.dat", "th06.v1.02h.js" for "th06.js".
//
// Example:
// PATCH_STACK *stack;
// MUST(Patch_OpenStack(dir, "th06", &game, nullptr, &stack));
// for (int32_t i = 0; i < Patch_GetCount(stack); i++) {
//     LOG_INFO("%s", Patch_Get(stack, i)->id);
// }
// Patch_CloseStack(stack);

typedef struct PATCH_STACK PATCH_STACK;

// Selects how a path of the game maps to a file in the game directory of a
// patch, <patch>/<game id>/.
typedef enum {
    // The file is named after the last component of the path, as for th06,
    // whose archives hold every file in one flat list.
    PATCH_LAYOUT_FLAT,
    // The file has the whole path below the game directory, as for th07,
    // whose archives keep their directories.
    PATCH_LAYOUT_PATHS,
} PATCH_LAYOUT;

// Tells what a file in the game directory of a patch does to the game.
typedef enum {
    // The file replaces the game's file of the same name.
    PATCH_FILE_DATA,
    // The file replaces the game's file and changes what happens in play,
    // so the stack changes gameplay.
    PATCH_FILE_GAMEPLAY,
    // The file is not used: the game cannot take that kind of file from a
    // patch yet.
    PATCH_FILE_IGNORED,
} PATCH_FILE_KIND;

// Describes a game to its patches.
typedef struct {
    // thcrap's name for the build of the original that the game ports, such
    // as "v1.02h".
    const char *build;
    PATCH_LAYOUT layout;
    // Returns the kind of a file in the game directory of a patch, given by
    // its path below that directory in lowercase and without the build,
    // such as "ecldata1.ecl". It is never called for a .jdiff file. A
    // nullptr classify makes every file PATCH_FILE_DATA.
    PATCH_FILE_KIND (*classify)(const char *name);
} PATCH_GAME;

typedef struct {
    // The id, "<repo>/<patch>".
    const char *id;
    // The title from patch.js, or the id when patch.js has none.
    const char *title;
    // The directory of the patch, ending with '/'.
    const char *dir;
} PATCH_INFO;

// Selects the directory of a patch that a JSON file is in.
typedef enum {
    // The patch directory itself, as for stringdefs.js and themes.js.
    PATCH_ROOT,
    // The game directory of the patch, as for spells.js and stringlocs.js.
    PATCH_GAME_DIR,
} PATCH_SCOPE;

// Opens the patches in dir that Patch_Select selects for game_id and
// choice, and logs the description of the selection, with a warning when
// the language is missing. Adds the font files that each patch's patch.js
// names in its object "fonts" to the font registry, in the order in which
// the patches apply, as thcrap does: a .bdf, .bmp or .rom file as a font
// file under its name, any other as a font. A file that does not add is
// left out, with a warning. game_id is the thcrap game id and the GAME_DESC
// id, such as "th06". A missing dir gives an empty stack. Reports failure
// only when dir exists and cannot be listed. The stack keeps a copy of
// game.
RESULT Patch_OpenStack(
    const char *dir, const char *game_id, const PATCH_GAME *game,
    const PATCH_CHOICE *choice, PATCH_STACK **out);

// Releases a stack. A nullptr stack does nothing.
void Patch_CloseStack(PATCH_STACK *stack);

// Returns the number of patches in the stack, 0 for a nullptr stack.
int32_t Patch_GetCount(const PATCH_STACK *stack);

// Returns the patch at index. Index 0 applies first. An index out of range
// is fatal.
const PATCH_INFO *Patch_Get(const PATCH_STACK *stack, int32_t index);

// Returns whether a patch of the stack has a file of the kind
// PATCH_FILE_GAMEPLAY.
bool Patch_ChangesGameplay(const PATCH_STACK *stack);

// Builds a VFS source with the game files of the patches. For a game path,
// it has the file of the last patch that has one. .jdiff files and files of
// the kind PATCH_FILE_IGNORED are not in it. The source is named "patches"
// and finds files through the stack's index, without access to the disk;
// it reads a file when the file is opened. The stack must outlive the
// source.
VFS_SOURCE *Patch_CreateSource(
    const PATCH_STACK *stack, const ALLOCATOR *allocator);

// Visits every patch's file of game path in the order in which the patches
// apply, in each patch the plain name before the build-specific one, as
// Patch_LoadJson merges them. The reader stays open only during the visit.
// Does nothing for a nullptr stack. Reports the first read or visit
// failure, and stops there.
RESULT Patch_VisitFiles(
    const PATCH_STACK *stack, const char *path,
    RESULT (*visit)(void *user, READER *reader), void *user);

// Merges the JSON file name of every patch into one tree, as thcrap merges
// the JSON files of a stack: in the order in which the patches apply, and in
// each patch the plain name before the build-specific one, each merged over
// the tree so far with Json_Merge. A file that is not an object replaces
// the tree. Returns nullptr when no patch has the file, or for a nullptr
// stack. A file that does not read or parse is left out, with a log line.
// The tree comes from allocator, which is meant to be an arena; the merged
// files stay in it too.
JSON_VALUE *Patch_LoadJson(
    const PATCH_STACK *stack, PATCH_SCOPE scope, const char *name,
    const ALLOCATOR *allocator);

// Returns thcrap's run configuration of the game: global.js, then
// "<game id>.js", each merged over the stack as Patch_LoadJson merges it
// from PATCH_ROOT, with the second merged over the first. Returns nullptr
// when no patch has either file, or for a nullptr stack.
JSON_VALUE *Patch_LoadSettings(
    const PATCH_STACK *stack, const ALLOCATOR *allocator);

// Returns the merged jdiff of the game file at path: the tree that
// Patch_LoadJson returns for "<name>.jdiff" in the game directory, where
// name is the file that path maps to.
JSON_VALUE *Patch_LoadDiff(
    const PATCH_STACK *stack, const char *path, const ALLOCATOR *allocator);

// Returns whether a patch replaces the game file at path, through the
// source of Patch_CreateSource, or has a jdiff for it. A nullptr stack
// returns false.
bool Patch_Touches(const PATCH_STACK *stack, const char *path);
