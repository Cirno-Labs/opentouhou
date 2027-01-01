#include "th02/audio.h"

#include "tests/th02/fakes/fake.h"

// A call that takes an id or flag keeps the last one under "<name>:<arg>".

#include <string.h>

RESULT PmdOutput_Open(const ALLOCATOR *allocator, PMD_OUTPUT **out)
{
    Fake_Called("PmdOutput_Open");
    return Fake_GetReturn("PmdOutput_Open", 0) != 0
        ? FAIL("PmdOutput_Open fake failure")
        : OK;
}

void PmdOutput_Close(PMD_OUTPUT *output)
{
    Fake_Called("PmdOutput_Close");
}

void Audio_InitMidi(
    const MIDI_ASSETS *songs, const MIDI_SETTINGS *settings, VFS *files)
{
    Fake_Called("Audio_InitMidi");
}

void Audio_InitMusic(
    PMD *pmd, PMD_OUTPUT *output, const MUSIC_ASSETS *songs,
    SETTINGS_MUSIC music)
{
    Fake_Called("Audio_InitMusic");
}

bool Audio_IsMidiPossible(void)
{
    Fake_Called("Audio_IsMidiPossible");
    return Fake_GetReturn("Audio_IsMidiPossible", 0) != 0;
}

void Audio_LoadMidiSong(MUSIC_ID song)
{
    Fake_Called("Audio_LoadMidiSong");
    Fake_SetReturn("Audio_LoadSong:song", song);
}

void Audio_LoadFmSong(MUSIC_ID song)
{
    Fake_Called("Audio_LoadFmSong");
    Fake_SetReturn("Audio_LoadSong:song", song);
}

void Audio_PlayMidiInit(void)
{
    Fake_Called("Audio_PlayMidiInit");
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

void Audio_FadeSong(int8_t speed)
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

void Audio_RestartMusic(SETTINGS_MUSIC music)
{
    Fake_Called("Audio_RestartMusic");
    Fake_SetReturn("Audio_RestartMusic:music", music);
}

RESULT Audio_Begin(const INPUT_TIME_SAMPLE *samples, size_t count)
{
    Fake_Called("Audio_Begin");
    const bool failed = Fake_GetReturn("Audio_Begin", 0) != 0;
    return failed ? FAIL("Audio_Begin fake failure") : OK;
}

RESULT Audio_End(void)
{
    Fake_Called("Audio_End");
    const bool failed = Fake_GetReturn("Audio_End", 0) != 0;
    return failed ? FAIL("Audio_End fake failure") : OK;
}

void Audio_InitEffects(PMD *pmd)
{
    Fake_Called("Audio_InitEffects");
}

void Audio_ResetEffects(void)
{
    Fake_Called("Audio_ResetEffects");
}

void Audio_PlayEffect(AUDIO_EFFECT id)
{
    Fake_Called("Audio_PlayEffect");
}

void Audio_UpdateEffects(void)
{
    Fake_Called("Audio_UpdateEffects");
}

void Audio_ForceEffect(AUDIO_EFFECT id)
{
    Fake_Called("Audio_ForceEffect");
    Fake_SetReturn("Audio_ForceEffect:id", id);
}
