#pragma once

#include "th02/assets/loaders/font_assets.h"
#include "th02/assets/loaders/scripts.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of the translation for the dialogue boxes
// (stage<stage>.txt) to the loaded dialogue.

// Edits the lines of each box of stage's dialogue as the section for
// stage<stage>.txt says. A box keeps its two lines: the lines past them
// are dropped, and a line past the 36 bytes that the box shows is cut,
// with a warning. New text goes to allocator.
RESULT TranslatorDialogue_Apply(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, uint8_t stage, DIALOGUE_ASSETS *dialogue);
