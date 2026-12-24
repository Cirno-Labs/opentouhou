#include "th03/assets/translator/apply.h"

#include "th03/assets/translator/cutscene.h"
#include "th03/assets/translator/lists.h"

RESULT Translator_Apply(
    const TRANSLATION *const translation, const ALLOCATOR *const allocator,
    PROGRAM_ASSETS *const assets)
{
    if (translation == nullptr) {
        return OK;
    }
    const TEXT_FONT *const font = &assets->font;
    MUST(TranslatorCutscene_Apply(
        translation, font, allocator, &assets->cutscenes));
    MUST(TranslatorLists_ApplyMusicRoom(
        translation, font, allocator, &assets->music_room));
    MUST(TranslatorLists_ApplyWinner(
        translation, font, allocator, &assets->winner));
    return OK;
}
