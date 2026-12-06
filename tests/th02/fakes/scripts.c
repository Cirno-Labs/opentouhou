#include "th02/assets/loaders/scripts.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Scripts_LoadPauseLabels(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *out)
{
    Fake_Called("Scripts_LoadPauseLabels");
    return Fake_GetReturn("Scripts_LoadPauseLabels", 0) != 0
        ? FAIL("Scripts_LoadPauseLabels fake failure")
        : OK;
}

void Scripts_FreePauseLabels(PAUSE_ASSETS *assets)
{
    Fake_Called("Scripts_FreePauseLabels");
}

RESULT Scripts_LoadBonusLabels(
    const TEXT_FONT *font, const ALLOCATOR *allocator, BONUS_ASSETS *out)
{
    Fake_Called("Scripts_LoadBonusLabels");
    return Fake_GetReturn("Scripts_LoadBonusLabels", 0) != 0
        ? FAIL("Scripts_LoadBonusLabels fake failure")
        : OK;
}

void Scripts_FreeBonusLabels(BONUS_ASSETS *assets)
{
    Fake_Called("Scripts_FreeBonusLabels");
}

RESULT Scripts_LoadDialogue(
    VFS *files, uint8_t stage, const TEXT_FONT *font,
    const ALLOCATOR *allocator, DIALOGUE_ASSETS *out)
{
    Fake_Called("Scripts_LoadDialogue");
    return Fake_GetReturn("Scripts_LoadDialogue", 0) != 0
        ? FAIL("Scripts_LoadDialogue fake failure")
        : OK;
}

void Scripts_FreeDialogue(DIALOGUE_ASSETS *assets)
{
    Fake_Called("Scripts_FreeDialogue");
}

RESULT Scripts_LoadStageTitles(
    const TEXT_FONT *font, const ALLOCATOR *allocator, STAGE_TITLE_ASSETS *out)
{
    Fake_Called("Scripts_LoadStageTitles");
    return Fake_GetReturn("Scripts_LoadStageTitles", 0) != 0
        ? FAIL("Scripts_LoadStageTitles fake failure")
        : OK;
}

void Scripts_FreeStageTitles(STAGE_TITLE_ASSETS *assets)
{
    Fake_Called("Scripts_FreeStageTitles");
}

RESULT Scripts_LoadDialogueScripts(const TEXT_FONT *font, DIALOGUE_SCRIPTS *out)
{
    Fake_Called("Scripts_LoadDialogueScripts");
    return Fake_GetReturn("Scripts_LoadDialogueScripts", 0) != 0
        ? FAIL("Scripts_LoadDialogueScripts fake failure")
        : OK;
}

RESULT Scripts_LoadMusicComments(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    size_t track_count, size_t lines_per_track, FONTS_TEXT *out)
{
    Fake_Called("Scripts_LoadMusicComments");
    return Fake_GetReturn("Scripts_LoadMusicComments", 0) != 0
        ? FAIL("Scripts_LoadMusicComments fake failure")
        : OK;
}

RESULT Scripts_LoadEndingStory(
    READER *reader, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_TEXT_SCRIPT *out)
{
    Fake_Called("Scripts_LoadEndingStory");
    return Fake_GetReturn("Scripts_LoadEndingStory", 0) != 0
        ? FAIL("Scripts_LoadEndingStory fake failure")
        : OK;
}

RESULT Scripts_LoadEndingVerdict(
    READER *story, READER *titles, const TEXT_FONT *font,
    const ALLOCATOR *allocator, ENDING_TEXT_SCRIPT *out)
{
    Fake_Called("Scripts_LoadEndingVerdict");
    return Fake_GetReturn("Scripts_LoadEndingVerdict", 0) != 0
        ? FAIL("Scripts_LoadEndingVerdict fake failure")
        : OK;
}

RESULT Scripts_LoadEndingLabels(
    const TEXT_FONT *font, const ALLOCATOR *allocator, ENDING_LABELS *out)
{
    Fake_Called("Scripts_LoadEndingLabels");
    return Fake_GetReturn("Scripts_LoadEndingLabels", 0) != 0
        ? FAIL("Scripts_LoadEndingLabels fake failure")
        : OK;
}
