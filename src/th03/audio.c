#include "th03/audio.h"

#include "core/base/assert.h"

#include <string.h>

#define M_TIMER_A_PERIOD 737280
#define M_SAMPLE_PERIOD 832

static struct {
    PMD *pmd;
    PMD_OUTPUT *output;
    const MUSIC_ASSETS *songs;
    uint64_t rendered;
    uint64_t faded;
    uint32_t phase;
    uint8_t timer_a;
    uint8_t volume;
    uint8_t speed;
    bool on;
    bool loaded;
} m_Music;

static const uint8_t m_Priorities[33] = {
    0,  0,  32, 16, 2,  18, 18, 18, 64, 16, 17, 2,
    17, 32, 18, 18, 18, 18, 32, 32, 18, 18, 14,
};

static const uint8_t m_Lengths[33] = {
    0,  0, 36, 16, 4,  16, 8,  10, 48, 80, 24, 17,
    11, 4, 80, 16, 48, 74, 50, 32, 24, 68, 0,
};

static PMD *m_Pmd;
static uint8_t m_Playing = 255;
static uint8_t m_Frame;

void Audio_InitMusic(
    PMD *const pmd, PMD_OUTPUT *const output, const MUSIC_ASSETS *const songs,
    const bool on)
{
    memset(&m_Music, 0, sizeof(m_Music));
    m_Music.pmd = pmd;
    m_Music.output = output;
    m_Music.songs = songs;
    m_Music.on = on;
}

RESULT Audio_Advance(const uint64_t elapsed_nanoseconds)
{
    if (m_Music.pmd == nullptr) {
        return OK;
    }
    const uint64_t milliseconds = elapsed_nanoseconds / 1000000;
    const uint64_t fraction = elapsed_nanoseconds % 1000000;
    const uint64_t units = milliseconds * (48 * M_SAMPLE_PERIOD)
        + fraction * (48 * M_SAMPLE_PERIOD) / 1000000;
    if (units > m_Music.faded) {
        const uint64_t time = m_Music.phase + units - m_Music.faded;
        uint64_t overflows = time / M_TIMER_A_PERIOD;
        m_Music.phase = (uint32_t)(time % M_TIMER_A_PERIOD);
        m_Music.faded = units;
        while (overflows-- != 0) {
            m_Music.timer_a++;
            if ((m_Music.timer_a & 7) == 0 && m_Music.speed != 0) {
                const unsigned volume =
                    (unsigned)m_Music.volume + m_Music.speed;
                if (volume > 255) {
                    m_Music.volume = 255;
                    m_Music.speed = 0;
                } else {
                    m_Music.volume = (uint8_t)volume;
                }
            }
        }
    }
    const uint64_t target = milliseconds * 48 + fraction * 48 / 1000000;
    if (target > m_Music.rendered) {
        MUST(PmdOutput_Render(
            m_Music.output, m_Music.pmd, target - m_Music.rendered));
        m_Music.rendered = target;
    }
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    if (m_Music.pmd != nullptr) {
        ASSERT(song >= 0 && song < MUSIC_COUNT);
        m_Music.volume = 255;
        m_Music.speed = 0;
        Pmd_SetSong(m_Music.pmd, m_Music.songs->songs[song]);
        m_Music.loaded = true;
    }
}

void Audio_StartSong(void)
{
    if (m_Music.pmd != nullptr && m_Music.on && m_Music.loaded) {
        m_Music.timer_a = m_Music.volume = m_Music.speed = 0;
        Pmd_Start(m_Music.pmd);
    }
}

void Audio_StopSong(void)
{
    if (m_Music.pmd != nullptr && m_Music.on) {
        m_Music.volume = 255;
        m_Music.speed = 0;
        Pmd_Stop(m_Music.pmd);
    }
}

void Audio_SwitchSong(const MUSIC_ID song)
{
    Audio_StopSong();
    Audio_LoadSong(song);
    Audio_StartSong();
}

void Audio_RestartMusic(const bool on)
{
    Audio_StopSong();
    m_Music.on = on;
    Audio_StartSong();
}

void Audio_FadeSong(const int8_t speed)
{
    ASSERT(speed > 0);
    if (m_Music.pmd != nullptr && m_Music.on) {
        m_Music.speed = (uint8_t)speed;
        Pmd_Fade(m_Music.pmd, speed);
    }
}

bool Audio_IsSongFaded(void)
{
    return m_Music.pmd == nullptr || !m_Music.on || m_Music.volume == 255;
}

bool Audio_IsMusicOn(void)
{
    return m_Music.pmd != nullptr && m_Music.on;
}

uint16_t Audio_GetSongMeasure(void)
{
    return Audio_IsMusicOn() ? Pmd_GetMeasure(m_Music.pmd) : 0;
}

void Audio_InitEffects(PMD *const pmd)
{
    m_Pmd = pmd;
    Audio_ResetEffects();
}

void Audio_ResetEffects(void)
{
    m_Playing = 255;
    m_Frame = 0;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    if (m_Pmd == nullptr || id < 0) {
        return;
    }
    ASSERT(id < 33);
    if (m_Playing == 255) {
        m_Playing = (uint8_t)id;
    } else if (m_Priorities[m_Playing] <= m_Priorities[id]) {
        m_Playing = (uint8_t)id;
        m_Frame = 0;
    }
}

void Audio_UpdateEffects(void)
{
    if (m_Pmd == nullptr || m_Playing == 255) {
        return;
    }
    if (m_Frame == 0) {
        const RESULT result = Pmd_PlayEffect(m_Pmd, m_Playing);
        if (!IS_OK(result)) {
            LOG_FATAL("PMD: %s", result.message);
        }
    }
    if (++m_Frame > m_Lengths[m_Playing]) {
        Audio_ResetEffects();
    }
}

void Audio_PlayEffectNow(const uint8_t id)
{
    ASSERT(id < 33);
    if (m_Pmd != nullptr) {
        const RESULT result = Pmd_PlayEffect(m_Pmd, id);
        if (!IS_OK(result)) {
            LOG_FATAL("PMD: %s", result.message);
        }
    }
}
