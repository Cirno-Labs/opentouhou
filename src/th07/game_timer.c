#include "th07/game_timer.h"

#include "shell/game/requests.h"

void GameTimer_Start(GAME_TIMER *const timer)
{
    timer->start = Shell_GetWallClock();
}

void GameTimer_Stop(GAME_TIMER *const timer)
{
    timer->start = 0;
}

uint64_t GameTimer_Measure(GAME_TIMER *const timer)
{
    const uint64_t now = Shell_GetWallClock();
    if (now < timer->start) {
        timer->start = 0;
    }
    const uint64_t elapsed = now - timer->start;
    timer->start = now;
    return elapsed;
}
