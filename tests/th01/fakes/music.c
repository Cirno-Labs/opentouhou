#include "th01/music.h"

#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/music.h"

FAKE_MUSIC fake_Music;

static MUSIC m_Music;

const MUSIC *const g_Music = &m_Music;

RESULT Music_Init(
    const ALLOCATOR *allocator, const MDRV_MUSIC *songs, size_t song_count,
    const MDRV_EFFECTS *effects)
{
    Fake_Called("Music_Init");
    return OK;
}

void Music_BindOutput(GAME_AUDIO *output)
{
    Fake_Called("Music_BindOutput");
}

void Music_Update(void)
{
    Fake_Called("Music_Update");
}

void Music_Play(size_t song)
{
    Fake_Called("Music_Play");
    fake_Music.song = song;
    fake_Music.plays++;
}

void Music_Fade(void)
{
    Fake_Called("Music_Fade");
    fake_Music.fades++;
}

void Music_Stop(void)
{
    Fake_Called("Music_Stop");
    fake_Music.stops++;
}

void Music_Effect(int16_t number)
{
    Fake_Called("Music_Effect");
}

void Music_Close(void)
{
    Fake_Called("Music_Close");
}
