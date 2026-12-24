#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/vfs/types.h"

// The translated text of one original data file, by unit: the highest copy
// of "<path>.lines" in a game's files. The original data never has one.

// Names the overlay of a data file: TEXT_OVERLAY_SUFFIX after its path.
// The overlay is UTF-8, with or without a BOM, one entry per line: the key,
// a tab, then the text, in which "\n", "\t", "\r" and "\\" stand for a line
// break, a tab, a carriage return and a backslash. A line that starts with
// '#' is a comment, and a blank line is skipped. Each key is a unit of the
// data file in dotted unsigned numbers, such as "3.12"; the reader of the
// data file says what the numbers count.
#define TEXT_OVERLAY_SUFFIX ".lines"

typedef struct TEXT_OVERLAY TEXT_OVERLAY;

// Reads the highest copy of the overlay of path in files. *out is nullptr
// when no copy exists. A line with no tab, an escape that the format lacks,
// a key that is no dotted number, or a key that the copy gave before is
// skipped with a warning.
RESULT TextOverlay_Load(
    VFS *files, const char *path, const ALLOCATOR *allocator,
    TEXT_OVERLAY **out);

// Releases overlay; nullptr does nothing.
void TextOverlay_Free(TEXT_OVERLAY *overlay);

// Returns the UTF-8 text of key, or nullptr when overlay is nullptr or has
// no text for key.
const char *TextOverlay_Find(const TEXT_OVERLAY *overlay, const char *key);
