#include "th01/music.h"

#include <string.h>

static MDRV *m_Driver;
static GAME_AUDIO *m_Output;
static MUSIC m_Music;

const MUSIC *const g_Music = &m_Music;

RESULT Music_Init(
    const ALLOCATOR *const allocator, const MDRV_MUSIC *const songs,
    const size_t song_count, const MDRV_EFFECTS *const effects)
{
    m_Output = nullptr;
    memset(&m_Music, 0, sizeof(m_Music));
    return Mdrv_Init(songs, song_count, effects, 8, 8, allocator, &m_Driver);
}

void Music_BindOutput(GAME_AUDIO *const output)
{
    m_Output = output;
}

void Music_Update(void)
{
    GameAudio_Render(m_Output, m_Driver, 800);
}

void Music_Play(const size_t song)
{
    m_Music.song = song;
    m_Music.play_count++;
    Mdrv_Play(m_Driver, song);
}

void Music_Fade(void)
{
    Mdrv_Fade(m_Driver, 1);
}

void Music_Stop(void)
{
    Mdrv_Stop(m_Driver);
}

void Music_Effect(const int16_t number)
{
    Mdrv_Effect(m_Driver, (uint16_t)number);
}

void Music_Close(void)
{
    m_Output = nullptr;
    m_Driver = nullptr;
}
