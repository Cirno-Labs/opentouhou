#include "th03/gameplay.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Gameplay_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    Fake_Called("Gameplay_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT Gameplay_Begin(
    SESSION *const session, const STAGE_INTRO_ASSETS *const pictures,
    const GAMEPLAY_ASSETS *const assets, const PI_IMAGE *const enemy,
    WAIT_CLOCK *const clock)
{
    Fake_Called("Gameplay_Begin");
    return Fake_GetReturn("Gameplay_Begin", 0) != 0
        ? FAIL("Gameplay_Begin fake failure")
        : OK;
}

GAMEPLAY_EVENTS Gameplay_Update(const INPUT_FRAME *const input)
{
    Fake_Called("Gameplay_Update");
    return fake_Screens.gameplay;
}

void Gameplay_Resume(const bool quit, const INPUT_FRAME *const input)
{
    Fake_Called("Gameplay_Resume");
}

void Gameplay_Shutdown(void)
{
    Fake_Called("Gameplay_Shutdown");
}

void Gameplay_GetView(GAMEPLAY_VIEW *const out)
{
    Fake_Called("Gameplay_GetView");
    memset(out, 0, sizeof(*out));
}
