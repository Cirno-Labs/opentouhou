// Implements th07/play_time.h: counts the calls in fake_PlayTime and keeps
// no clock.
#include "th07/play_time.h"

#include "tests/th07/fakes/fake.h"

FAKE_PLAY_TIME fake_PlayTime;

void PlayTime_AddRun(PLAY_CLOCK *const clock, PLAY_STATS_RECORD *const stats)
{
    fake_PlayTime.run_adds++;
}

void PlayTime_Add(PLAY_CLOCK *const clock, PLAY_STATS_RECORD *const stats)
{
    fake_PlayTime.adds++;
}

void PlayTime_Restart(PLAY_CLOCK *const clock)
{
    fake_PlayTime.restarts++;
}

void PlayTime_Stop(PLAY_CLOCK *const clock)
{
    fake_PlayTime.stops++;
}
