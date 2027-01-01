#include "th01/audio.h"

#include "tests/th01/fakes/audio.h"
#include "tests/th01/fakes/fake.h"

FAKE_AUDIO fake_Audio;

static MUSIC m_Music;
static MUSIC_ID m_Song;

const MUSIC *const g_Music = &m_Music;

RESULT Audio_InitDriver(
    const ALLOCATOR *allocator, const MDRV_SONG *songs, size_t song_count,
    const MDRV_EFFECTS *effects)
{
    Fake_Called("Audio_InitDriver");
    return OK;
}

void Audio_ShutdownDriver(void)
{
    Fake_Called("Audio_ShutdownDriver");
}

void Audio_InitMidi(const MIDI_SETTINGS *const settings, VFS *const files)
{
    Fake_Called("Audio_InitMidi");
}

RESULT Audio_Advance(const uint64_t elapsed_nanoseconds)
{
    Fake_Called("Audio_Advance");
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    Fake_Called("Audio_LoadSong");
    m_Song = song;
}

void Audio_StartSong(void)
{
    Fake_Called("Audio_StartSong");
}

void Audio_FadeSong(const int8_t speed)
{
    Fake_Called("Audio_FadeSong");
}

void Audio_StopSong(void)
{
    Fake_Called("Audio_StopSong");
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    Fake_Called("Audio_PlayEffect");
    fake_Audio.effect = id;
}

void Audio_ForceStartSong(void)
{
    Fake_Called("Audio_ForceStartSong");
    fake_Audio.song = m_Song;
    fake_Audio.plays++;
}

void Audio_ForceFadeSong(const int8_t speed)
{
    Fake_Called("Audio_ForceFadeSong");
    fake_Audio.fades++;
}

void Audio_ForceStopSong(void)
{
    Fake_Called("Audio_ForceStopSong");
    fake_Audio.stops++;
}
