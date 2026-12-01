#include "th03/screens/opening.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Opening_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, OPENING_ASSETS *const out)
{
    Fake_Called("Opening_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Opening_Begin(
    const OPENING_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock)
{
    Fake_Called("Opening_Begin");
}

void Opening_Return(void)
{
    Fake_Called("Opening_Return");
}

OPENING_EVENTS Opening_Update(
    const INPUT_FRAME *const input, const bool music_available)
{
    Fake_Called("Opening_Update");
    return fake_Screens.opening;
}
