#pragma once

#include "th04/assets/loaders/cutscene.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of translation.txt for the ending scripts
// (op/_ED<character><shot><ending>.TXT) to the loaded cutscenes.

// Edits each ending script that translation has a section for, then lays
// the script out again, so that a longer line opens a new box. New glyphs
// and commands go to allocator.
RESULT TranslatorCutscene_Apply(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, CUTSCENE_ASSETS *assets);
