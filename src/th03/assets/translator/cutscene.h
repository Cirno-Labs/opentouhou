#pragma once

#include "th03/assets/loaders/cutscene.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of the translation for the campaign scripts, the
// dialogue (@<character>DM<part>.TXT) and the endings (@<character>ED.TXT),
// to the loaded cutscenes.

// Edits each script that translation has a section for. New glyphs and
// commands go to allocator.
RESULT TranslatorCutscene_Apply(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, CUTSCENE_ASSETS *assets);
