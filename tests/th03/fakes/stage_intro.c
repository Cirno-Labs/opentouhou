#include "th03/screens/stage_intro.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT StageIntro_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const out)
{
    Fake_Called("StageIntro_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void StageIntro_DrawBackground(
    const STAGE_INTRO_ASSETS *const assets, const SESSION *const session)
{
    Fake_Called("StageIntro_DrawBackground");
}

void StageIntro_Begin(
    const STAGE_INTRO_ASSETS *const assets, const GAMEPLAY_ASSETS *const battle,
    const SELECTION_ASSETS *const portraits, const SESSION *const session,
    WAIT_CLOCK *const clock)
{
    Fake_Called("StageIntro_Begin");
}

STAGE_INTRO_EVENTS StageIntro_Update(const INPUT_FRAME *const input)
{
    Fake_Called("StageIntro_Update");
    return fake_Screens.stage_intro;
}
