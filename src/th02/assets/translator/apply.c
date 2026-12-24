#include "th02/assets/translator/apply.h"

#include "th02/assets/translator/dialogue.h"
#include "th02/assets/translator/lists.h"
#include "th02/session.h"

RESULT Translator_Apply(
    const TRANSLATION *const translation, const ALLOCATOR *const allocator,
    PROGRAM_ASSETS *const assets)
{
    if (translation == nullptr) {
        return OK;
    }
    const TEXT_FONT *const font = &assets->font;
    for (uint8_t stage = 0; stage < STAGE_COUNT; stage++) {
        DIALOGUE_ASSETS *const dialogue =
            &assets->gameplay.bosses.stages[stage];
        MUST(TranslatorDialogue_Apply(
            translation, font, allocator, stage, dialogue));
    }
    MUST(TranslatorLists_ApplyMusicRoom(
        translation, font, allocator, &assets->music_room));
    MUST(TranslatorLists_ApplyEnding(
        translation, font, allocator, &assets->ending));
    return OK;
}
