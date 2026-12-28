#pragma once

#include "core/base/result.h"
#include "core/text/font.h"

#include <stddef.h>

// Holds the fonts that the process can open by family name, as GDI's font
// table does, and by file name the font files that FONT cannot open, such
// as bitmap fonts and ROM dumps. Use it from the main thread.

// Adds a copy of the font in data under every family and full name in its
// name table. For a name added twice, the later font wins. source names it
// in messages.
RESULT FontRegistry_Add(const char *source, const void *data, size_t size);

// Adds a copy of the file in data under name, such as FONT.ROM. For a name
// added twice, the later file wins. source names it in messages.
void FontRegistry_AddFile(
    const char *name, const char *source, const void *data, size_t size);

// Finds the file added under name, ignoring ASCII case. The data stays the
// registry's until Reset. Returns whether the registry has it.
bool FontRegistry_FindFile(const char *name, const void **data, size_t *size);

// Adds the system's installed font that has family, as FontRegistry_Add
// does, without overriding the names of added fonts. Reports failure when
// the system has none; a substitute the system offers does not count.
RESULT FontRegistry_AddSystemFont(const char *family);

// Adds data, the system's font for family, and takes data, which Mem_Free
// releases. Reports failure, and adds nothing, when no face is named
// family. For the platform implementations of FontRegistry_AddSystemFont.
RESULT FontRegistry_AddSystemData(
    const char *source, uint8_t *data, size_t size, const char *family);

// Reads the file at path and adds it as FontRegistry_AddSystemData does.
RESULT FontRegistry_AddSystemFile(const char *path, const char *family);

// Forgets every added font and file; free the opened fonts first. With
// use_system, a family that no added font has is looked up among the
// system's fonts.
void FontRegistry_Reset(bool use_system);

// Opens the Regular face of family at pixel_height, from an added font,
// else, when Reset allowed it, from the system's. family matches the
// family, full and typographic family names in any language, ignoring ASCII
// case. Reports failure when neither has it. An added Bold face of family
// draws the font's bold text (Font_SetBold).
RESULT FontRegistry_Open(const char *family, float pixel_height, FONT **out);
