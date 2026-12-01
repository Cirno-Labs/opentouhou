#include "th03/screens/winner.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Winner_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, WINNER_ASSETS *const out)
{
    Fake_Called("Winner_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Winner_Begin(
    const WINNER_ASSETS *const assets, const SELECTION_ASSETS *const portraits,
    const SESSION *const session, const uint8_t played[2],
    WAIT_CLOCK *const clock)
{
    Fake_Called("Winner_Begin");
}

WINNER_EVENTS Winner_Update(const INPUT_FRAME *const input)
{
    Fake_Called("Winner_Update");
    return fake_Screens.winner;
}
