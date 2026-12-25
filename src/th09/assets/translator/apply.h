#pragma once

#include "core/base/result.h"
#include "core/text/translation.h"

#include <stddef.h>
#include <stdint.h>

// Applies the edits of the translation's msg/ and end/ files to the
// dialogue and ending scripts (docs/TRANSLATIONS.md), as the game loads
// them.

// Keeps translation, which may be nullptr, until Translator_Free, and
// marks the files of the scripts as used. Call before
// Translation_WarnUnused.
void Translator_Init(const TRANSLATION *translation);

// Forgets the translation.
void Translator_Free(void);

// Sets *out to a copy of the size bytes of the dialogue file path with its
// edits applied, and *out_size to its size. Mem_Free releases the copy. A file
// without edits is copied unchanged.
RESULT Translator_EditMsg(
    const char *path, const uint8_t *data, size_t size, uint8_t **out,
    size_t *out_size);

// Returns a copy of the size bytes of the ending file path with its edits
// applied, and sets *out_size to its size. Mem_Free releases the copy.
uint8_t *Translator_EditEnding(
    const char *path, const uint8_t *data, size_t size, size_t *out_size);
