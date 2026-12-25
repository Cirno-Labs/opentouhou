#include "th05/assets/translator/apply.h"

#include "th05/assets/translator/cutscene.h"
#include "th05/assets/translator/dialogue.h"
#include "th05/assets/translator/lists.h"

RESULT Translator_Apply(
    const TRANSLATION *const translation, const ALLOCATOR *const allocator,
    PROGRAM_ASSETS *const assets)
{
    if (translation == nullptr) {
        return OK;
    }
    const TEXT_FONT *const font = &assets->font;
    MUST(TranslatorCutscene_Apply(
        translation, font, allocator, &assets->cutscene));
    MUST(TranslatorDialogue_Apply(
        translation, font, allocator, &assets->dialogue));
    MUST(TranslatorLists_ApplyMusicRoom(
        translation, font, allocator, &assets->music));
    MUST(TranslatorLists_ApplyVerdict(
        translation, font, allocator, assets->verdict.data));
    MUST(TranslatorLists_ApplyStageTitles(
        translation, font, allocator, &assets->gameplay));
    return OK;
}
