#pragma once

#include "th02/assets/loaders/font_assets.h"
#include "th02/assets/loaders/scripts.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of the translation for the dialogue boxes
// (stage<stage>.txt) to the loaded dialogue.

// Edits a stage's boxes from stage<stage>.txt; new text comes from allocator.
// Lines past a box's two are dropped and lines past 36 bytes are cut, with a
// warning.
RESULT TranslatorDialogue_Apply(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, uint8_t stage, DIALOGUE_ASSETS *dialogue);
