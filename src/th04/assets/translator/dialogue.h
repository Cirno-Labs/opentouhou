#pragma once

#include "th04/assets/loaders/dialogue.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of translation.txt for the dialogue scripts
// (main/_DM<character><stage>.TXT and main/_DM<character>4B.TXT) to the
// loaded dialogue.

// Edits each dialogue script that translation has a section for. New
// glyphs and commands go to allocator.
RESULT TranslatorDialogue_Apply(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, DIALOGUE_ASSETS *assets);
