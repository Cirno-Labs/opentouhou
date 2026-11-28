#include "th02/screens/game_over.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void GameOver_Init(void)
{
    Fake_Called("GameOver_Init");
}

void GameOver_Begin(const TH02_SESSION *session)
{
    Fake_Called("GameOver_Begin");
}

GAME_OVER_EVENT GameOver_Update(uint16_t keys)
{
    Fake_Called("GameOver_Update");
    return (GAME_OVER_EVENT)Fake_GetReturn("GameOver_Update", 0);
}

void GameOver_Resume(void)
{
    Fake_Called("GameOver_Resume");
}
