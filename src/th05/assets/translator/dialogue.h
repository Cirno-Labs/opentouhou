#pragma once

#include "th05/assets/loaders/dialogue.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of translation.txt for the dialogue scripts
// (main/_DM0<stage>.TX2, and main/_DM08.TX2 and main/_DM09.TX2 of the
// Stage 4 survivors) to the loaded dialogue.

// Edits each dialogue file that translation has a section for: the scripts
// of all characters in it. New glyphs and commands go to allocator.
RESULT TranslatorDialogue_Apply(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, DIALOGUE_ASSETS *assets);
