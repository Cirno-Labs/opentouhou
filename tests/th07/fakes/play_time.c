// Implements th07/play_time.h: counts the calls in fake_PlayTime and keeps
// no clock.
#include "th07/play_time.h"

#include "tests/th07/fakes/fake.h"

FAKE_PLAY_TIME fake_PlayTime;

void PlayTime_AddRun(void)
{
    fake_PlayTime.run_adds++;
}

void PlayTime_Add(void)
{
    fake_PlayTime.adds++;
}

void PlayTime_Restart(void)
{
    fake_PlayTime.restarts++;
}

void PlayTime_Stop(void)
{
    fake_PlayTime.stops++;
}
