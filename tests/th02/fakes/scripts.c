#include "th02/assets/scripts.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Scripts_LoadPauseLabels(
    const ALLOCATOR *allocator, PAUSE_MENU_ASSETS *out)
{
    Fake_Called("Scripts_LoadPauseLabels");
    return Fake_GetReturn("Scripts_LoadPauseLabels", 0) != 0
        ? FAIL("Scripts_LoadPauseLabels fake failure")
        : OK;
}

void Scripts_FreePauseLabels(PAUSE_MENU_ASSETS *assets)
{
    Fake_Called("Scripts_FreePauseLabels");
}

RESULT Scripts_LoadBonusLabels(
    const ALLOCATOR *allocator, STAGE_BONUS_ASSETS *out)
{
    Fake_Called("Scripts_LoadBonusLabels");
    return Fake_GetReturn("Scripts_LoadBonusLabels", 0) != 0
        ? FAIL("Scripts_LoadBonusLabels fake failure")
        : OK;
}

void Scripts_FreeBonusLabels(STAGE_BONUS_ASSETS *assets)
{
    Fake_Called("Scripts_FreeBonusLabels");
}

RESULT Scripts_LoadDialogue(
    VFS *files, uint8_t stage, const ALLOCATOR *allocator, DIALOGUE_ASSETS *out)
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
    const ALLOCATOR *allocator, STAGE_TITLE_ASSETS *out)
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

RESULT Scripts_LoadDialogueScripts(DIALOGUE_SCRIPTS *out)
{
    Fake_Called("Scripts_LoadDialogueScripts");
    return Fake_GetReturn("Scripts_LoadDialogueScripts", 0) != 0
        ? FAIL("Scripts_LoadDialogueScripts fake failure")
        : OK;
}

RESULT Scripts_LoadMusicComments(
    VFS *files, const DRAW_TEXT_FONT *font, const ALLOCATOR *allocator,
    size_t track_count, size_t lines_per_track, DRAW_TEXT *out)
{
    Fake_Called("Scripts_LoadMusicComments");
    return Fake_GetReturn("Scripts_LoadMusicComments", 0) != 0
        ? FAIL("Scripts_LoadMusicComments fake failure")
        : OK;
}

RESULT Scripts_LoadEndingStory(
    READER *reader, const DRAW_TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_TEXT_SCRIPT *out)
{
    Fake_Called("Scripts_LoadEndingStory");
    return Fake_GetReturn("Scripts_LoadEndingStory", 0) != 0
        ? FAIL("Scripts_LoadEndingStory fake failure")
        : OK;
}

RESULT Scripts_LoadEndingVerdict(
    READER *story, READER *titles, const DRAW_TEXT_FONT *font,
    const ALLOCATOR *allocator, ENDING_TEXT_SCRIPT *out)
{
    Fake_Called("Scripts_LoadEndingVerdict");
    return Fake_GetReturn("Scripts_LoadEndingVerdict", 0) != 0
        ? FAIL("Scripts_LoadEndingVerdict fake failure")
        : OK;
}

RESULT Scripts_LoadEndingLabels(
    const DRAW_TEXT_FONT *font, const ALLOCATOR *allocator, ENDING_LABELS *out)
{
    Fake_Called("Scripts_LoadEndingLabels");
    return Fake_GetReturn("Scripts_LoadEndingLabels", 0) != 0
        ? FAIL("Scripts_LoadEndingLabels fake failure")
        : OK;
}
