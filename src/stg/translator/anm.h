#pragma once

#include "core/base/result.h"
#include "core/image.h"

#include <stddef.h>
#include <stdint.h>

// Edits the ANM files of th06 to th10 as the anm/<name>.toml files of
// translations say (docs/TRANSLATIONS.md): sprites, script instructions,
// and the size, picture and pieces of each entry's image.

typedef struct TRANSLATOR_ANM TRANSLATOR_ANM;

// Opens the picture at path, a game file as the game would open it, into
// *out.
typedef RESULT (*TRANSLATOR_ANM_OPEN_PICTURE)(
    void *user, const char *path, IMAGE *out);

// Returns an empty set of edits, which TranslatorAnm_Free releases.
TRANSLATOR_ANM *TranslatorAnm_Create(void);

// Releases edit; nullptr does nothing.
void TranslatorAnm_Free(TRANSLATOR_ANM *edit);

// Reads the size bytes of an anm/<name>.toml file into edit, where source
// names it. Each edit it gives replaces the edit of the same unit read
// before. A mistake skips its edit, or the whole file when it is not TOML,
// with a warning.
void TranslatorAnm_Read(
    TRANSLATOR_ANM *edit, const char *text, size_t size, const char *source);

// Tells whether edit holds no edits.
bool TranslatorAnm_IsEmpty(const TRANSLATOR_ANM *edit);

// Sets *out to a copy of the size bytes of the ANM file anm with edit
// applied, which Mem_Free releases, and *out_size to its size. An edit of
// a unit the file lacks, or whose picture fails to open, is skipped with a
// warning. Fails on a malformed file.
RESULT TranslatorAnm_Apply(
    const TRANSLATOR_ANM *edit, const uint8_t *anm, size_t size,
    TRANSLATOR_ANM_OPEN_PICTURE open_picture, void *user, uint8_t **out,
    size_t *out_size);
