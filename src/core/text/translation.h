#pragma once

#include "core/base/allocator.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/text/string_table.h"
#include "core/vfs/types.h"

#include <stdint.h>

// Reads translation.txt, the file that puts a game's text into another
// language, and hands its edits to the game. docs/TRANSLATIONS.md
// describes the file and the words used here: section, edit, key, unit.

// This module only reads the file. A game uses it in three steps, which
// docs/ARCHITECTURE.md describes under Translations:
//
// 1. Translation_Load reads the file, right before the string table loads.
// 2. The game's generated Strings_Translate replaces strings with those of
//    the [strings] section, before any loader runs: loaders copy strings
//    into their assets.
// 3. After the asset block, the game's Translator_Apply, if it has one,
//    asks Translation_FindFile for the edits of each data file it knows,
//    and makes them in the loaded structures.
//
// A mistake in the file never stops the game: the edit is skipped with a
// warning that names the file and line where it was written.

// The translation file, read through the VFS like every other game file.
// The program and each mod may carry a copy.
#define TRANSLATION_PATH "translation.txt"

typedef struct TRANSLATION TRANSLATION;

// The commands that a block may add, and nothing else. A script that has
// no command of some kind skips it with a warning.
typedef enum {
    TRANSLATION_COMMAND_TEXT, // "text TEXT": text to add
    TRANSLATION_COMMAND_BOX, // "box": wait for a key, then a new box
    TRANSLATION_COMMAND_COLOR, // "color N": draw the text after it in color N
    TRANSLATION_COMMAND_GAIJI, // "gaiji N": draw gaiji character N
    TRANSLATION_COMMAND_DELAY, // "delay N": wait N frames
    // "key" or "key N": wait for a key. Where the script takes N, it waits
    // at most N frames, and 0 waits as long as it takes.
    TRANSLATION_COMMAND_KEY,
} TRANSLATION_COMMAND_KIND;

// One command of a block, the list of commands that a before or after
// edit adds. source and line say where the command was written, for
// warnings.
typedef struct {
    TRANSLATION_COMMAND_KIND kind;
    const char *text; // a TEXT command's text, else ""
    int32_t number; // the number of COLOR, GAIJI, DELAY, or KEY N
    bool has_number; // whether the command was written with a number
    const char *source;
    int32_t line;
} TRANSLATION_COMMAND;

typedef ARRAY(TRANSLATION_COMMAND) TRANSLATION_COMMANDS;

typedef enum {
    TRANSLATION_EDIT_REPLACE,
    TRANSLATION_EDIT_DELETE,
    TRANSLATION_EDIT_INSERT_BEFORE,
    TRANSLATION_EDIT_INSERT_AFTER,
    TRANSLATION_EDIT_IMAGE,
} TRANSLATION_EDIT_KIND;

// One edit in a data file's section. kind says which member of the union
// holds its data; a DELETE has none. source and line say where the edit was
// written, for warnings.
typedef struct {
    TRANSLATION_EDIT_KIND kind;
    const char *key; // "" for an IMAGE
    union {
        const char *text; // REPLACE: the new text; IMAGE: the image's path
        TRANSLATION_COMMANDS commands; // INSERT_BEFORE, INSERT_AFTER: the block
    };
    const char *source;
    int32_t line;
} TRANSLATION_EDIT;

typedef ARRAY(TRANSLATION_EDIT) TRANSLATION_EDITS;

// All edits of one data file, in the order they were read. source and
// line say where the section was first named, for warnings.
typedef struct {
    const char *path;
    TRANSLATION_EDITS edits;
    const char *source;
    int32_t line;
} TRANSLATION_FILE;

// Reads every copy of path (usually TRANSLATION_PATH) in files. Sets *out
// to nullptr when there is none. Fails only when a copy cannot be read;
// mistakes inside a file are warnings.
RESULT Translation_Load(
    VFS *files, const char *path, const ALLOCATOR *allocator,
    TRANSLATION **out);

// Releases translation; nullptr does nothing.
void Translation_Free(TRANSLATION *translation);

// Returns the edits for the data file at path, or nullptr when there are
// none or translation is nullptr. It also marks that section used, so that
// Translation_WarnUnused does not warn about it.
const TRANSLATION_FILE *Translation_FindFile(
    const TRANSLATION *translation, const char *path);

// Returns the lines of the [strings] section, which replace strings of
// strings.txt, in the order they were read, and sets *count to how many.
// For a nullptr translation it returns nullptr and sets *count to 0.
// Strings_Translate is its usual caller.
const STRING_TABLE_OVERRIDE *Translation_GetStrings(
    const TRANSLATION *translation, int32_t *count);

// Warns about each section that no Translation_FindFile call asked for:
// the game translates no data file by that name, which usually means a
// mistyped path. Call it after step 3 above. nullptr does nothing.
void Translation_WarnUnused(const TRANSLATION *translation);

// Reads key as count numbers joined by '.', such as "3.12" for two, into
// numbers. Returns false when key has another shape. A number with a
// leading zero is refused too, so that a unit is written only one way:
// "3.12", never "3.012".
bool Translation_ParseKey(const char *key, int32_t count, int32_t *numbers);

// Returns the edit in file that replaces or deletes the unit named key, or
// nullptr when there is none. When several copies of the translation edit
// the same unit, the one read last wins. file may be nullptr.
const TRANSLATION_EDIT *TranslationFile_FindEdit(
    const TRANSLATION_FILE *file, const char *key);

// Goes through the edits in file that insert a block before the unit
// named key (kind INSERT_BEFORE) or after it (INSERT_AFTER), in the order
// they were read. Each call returns the next such edit, or nullptr when
// there are no more. *cursor keeps the place between calls: set it to -1
// before the first call. file may be nullptr. A loop over them:
//
//     int32_t cursor = -1;
//     const TRANSLATION_EDIT *edit;
//     while ((edit = TranslationFile_NextInsert(file, key, kind, &cursor)))
//         ...
const TRANSLATION_EDIT *TranslationFile_NextInsert(
    const TRANSLATION_FILE *file, const char *key, TRANSLATION_EDIT_KIND kind,
    int32_t *cursor);

// Warns about each edit of file that names a key the data file does not
// have, and about each image edit, since no game applies images yet.
// structure is the loaded data file, passed on to has_key, which tells
// whether it has key. file may be nullptr.
void TranslationFile_WarnUnknown(
    const TRANSLATION_FILE *file, const void *structure,
    bool (*has_key)(const void *structure, const char *key));

// Warns that edit is skipped because of problem (for example "the data
// file has no such line"), naming its file and line.
void TranslationEdit_Warn(const TRANSLATION_EDIT *edit, const char *problem);

// Warns that command is skipped because of problem (for example "a
// command that this file does not take"), naming its file and line.
void TranslationCommand_Warn(
    const TRANSLATION_COMMAND *command, const char *problem);
