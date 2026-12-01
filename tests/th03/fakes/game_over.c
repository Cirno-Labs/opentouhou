#include "th03/screens/game_over.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT GameOver_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    Fake_Called("GameOver_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void GameOver_Begin(
    const GAME_OVER_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock)
{
    Fake_Called("GameOver_Begin");
}

GAME_OVER_EVENTS GameOver_Update(const INPUT_FRAME *const input)
{
    Fake_Called("GameOver_Update");
    return fake_Screens.game_over;
}
