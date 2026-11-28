#include "th02/audio.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT (*g_AudioRenderClock)(GAME_AUDIO *output, PMD *pmd, size_t frames);

RESULT Audio_Prepare(const ALLOCATOR *allocator, GAME_AUDIO **out)
{
    Fake_Called("Audio_Prepare");
    return Fake_GetReturn("Audio_Prepare", 0) != 0
        ? FAIL("Audio_Prepare fake failure")
        : OK;
}

RESULT Audio_Render(GAME_AUDIO *output, PMD *pmd, size_t frames)
{
    Fake_Called("Audio_Render");
    return Fake_GetReturn("Audio_Render", 0) != 0
        ? FAIL("Audio_Render fake failure")
        : OK;
}

void Audio_Free(GAME_AUDIO *output)
{
    Fake_Called("Audio_Free");
}

void Audio_InitWait(MUSIC_WAIT *wait)
{
    Fake_Called("Audio_InitWait");
}

void Audio_StartWait(MUSIC_WAIT *wait)
{
    Fake_Called("Audio_StartWait");
}

void Audio_StopWait(MUSIC_WAIT *wait)
{
    Fake_Called("Audio_StopWait");
}

void Audio_AdvanceWait(MUSIC_WAIT *wait, uint32_t frames)
{
    Fake_Called("Audio_AdvanceWait");
}

void Audio_FadeOutWait(MUSIC_WAIT *wait, uint8_t speed)
{
    Fake_Called("Audio_FadeOutWait");
}

bool Audio_WaitReady(const MUSIC_WAIT *wait)
{
    Fake_Called("Audio_WaitReady");
    return Fake_GetReturn("Audio_WaitReady", 0) != 0;
}

void Audio_InitClock(PMD *pmd, GAME_AUDIO *output, MUSIC_WAIT *wait)
{
    Fake_Called("Audio_InitClock");
}

void Audio_Begin(const INPUT_TIME_SAMPLE *samples, size_t count)
{
    Fake_Called("Audio_Begin");
}

void Audio_Advance(INPUT_TIME_KIND kind)
{
    Fake_Called("Audio_Advance");
}

void Audio_Effect(PMD *pmd)
{
    Fake_Called("Audio_Effect");
}

void Audio_End(void)
{
    Fake_Called("Audio_End");
}

bool Audio_Failed(void)
{
    Fake_Called("Audio_Failed");
    return Fake_GetReturn("Audio_Failed", 0) != 0;
}

RESULT Audio_TakeError(void)
{
    Fake_Called("Audio_TakeError");
    return Fake_GetReturn("Audio_TakeError", 0) != 0
        ? FAIL("Audio_TakeError fake failure")
        : OK;
}

void Audio_InitEffects(PMD *pmd)
{
    Fake_Called("Audio_InitEffects");
}

void Audio_ResetEffects(void)
{
    Fake_Called("Audio_ResetEffects");
}

void Audio_PlayEffect(SOUND_EFFECT id)
{
    Fake_Called("Audio_PlayEffect");
}

void Audio_UpdateEffects(void)
{
    Fake_Called("Audio_UpdateEffects");
}

void Audio_ForceEffect(SOUND_EFFECT id)
{
    Fake_Called("Audio_ForceEffect");
}
