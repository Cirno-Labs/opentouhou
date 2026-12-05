// Implements th07/game_timer.h: counts the calls in fake_GameTimer, and
// every timer measures 0.
#include "th07/game_timer.h"

#include "tests/th07/fakes/fake.h"

FAKE_GAME_TIMER fake_GameTimer;

void GameTimer_Start(GAME_TIMER *const timer)
{
    fake_GameTimer.starts++;
}

void GameTimer_Stop(GAME_TIMER *const timer)
{
    fake_GameTimer.stops++;
}

uint64_t GameTimer_Measure(GAME_TIMER *const timer)
{
    fake_GameTimer.measures++;
    return 0;
}
