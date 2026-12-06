#include "th01/audio.h"

#include "tests/th01/fakes/audio.h"
#include "tests/th01/fakes/fake.h"

FAKE_AUDIO fake_Audio;

static MUSIC m_Music;
static size_t m_Song;

const MUSIC *const g_Music = &m_Music;

RESULT Audio_InitMusic(
    const ALLOCATOR *allocator, const MDRV_MUSIC *songs, size_t song_count,
    const MDRV_EFFECTS *effects)
{
    Fake_Called("Audio_InitMusic");
    return OK;
}

void Audio_ShutdownMusic(void)
{
    Fake_Called("Audio_ShutdownMusic");
}

void Audio_Advance(void)
{
    Fake_Called("Audio_Advance");
}

void Audio_LoadSong(const size_t song)
{
    Fake_Called("Audio_LoadSong");
    m_Song = song;
}

void Audio_StartSong(void)
{
    Fake_Called("Audio_StartSong");
}

void Audio_FadeSong(void)
{
    Fake_Called("Audio_FadeSong");
}

void Audio_StopSong(void)
{
    Fake_Called("Audio_StopSong");
}

void Audio_PlayEffect(const SOUND_EFFECT id)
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

void Audio_ForceFadeSong(void)
{
    Fake_Called("Audio_ForceFadeSong");
    fake_Audio.fades++;
}

void Audio_ForceStopSong(void)
{
    Fake_Called("Audio_ForceStopSong");
    fake_Audio.stops++;
}
