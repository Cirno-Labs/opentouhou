#include "th02/audio.h"

#include "tests/th02/fakes/fake.h"

// A call that takes an id or flag keeps the last one under "<name>:<arg>".

#include <string.h>

RESULT PmdOutput_Create(const ALLOCATOR *allocator, PMD_OUTPUT **out)
{
    Fake_Called("PmdOutput_Create");
    return Fake_GetReturn("PmdOutput_Create", 0) != 0
        ? FAIL("PmdOutput_Create fake failure")
        : OK;
}

void PmdOutput_Free(PMD_OUTPUT *output)
{
    Fake_Called("PmdOutput_Free");
}

void Audio_InitMusic(
    PMD *pmd, PMD_OUTPUT *output, const MUSIC_ASSETS *songs, bool on)
{
    Fake_Called("Audio_InitMusic");
}

void Audio_LoadSong(MUSIC_ID song)
{
    Fake_Called("Audio_LoadSong");
    Fake_SetReturn("Audio_LoadSong:song", song);
}

void Audio_StartSong(void)
{
    Fake_Called("Audio_StartSong");
}

void Audio_StopSong(void)
{
    Fake_Called("Audio_StopSong");
}

void Audio_SwitchSong(MUSIC_ID song)
{
    Fake_Called("Audio_SwitchSong");
    Fake_SetReturn("Audio_SwitchSong:song", song);
}

void Audio_FadeSong(uint8_t speed)
{
    Fake_Called("Audio_FadeSong");
}

bool Audio_IsSongFaded(void)
{
    Fake_Called("Audio_IsSongFaded");
    return Fake_GetReturn("Audio_IsSongFaded", 1) != 0;
}

uint16_t Audio_GetSongMeasure(void)
{
    Fake_Called("Audio_GetSongMeasure");
    return (uint16_t)Fake_GetReturn("Audio_GetSongMeasure", 0);
}

bool Audio_IsMusicOn(void)
{
    Fake_Called("Audio_IsMusicOn");
    return Fake_GetReturn("Audio_IsMusicOn", 1) != 0;
}

void Audio_RestartMusic(bool on)
{
    Fake_Called("Audio_RestartMusic");
    Fake_SetReturn("Audio_RestartMusic:on", on);
}

void Audio_Begin(const INPUT_TIME_SAMPLE *samples, size_t count)
{
    Fake_Called("Audio_Begin");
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
    Fake_SetReturn("Audio_ForceEffect:id", id);
}
