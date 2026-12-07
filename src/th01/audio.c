#include "th01/audio.h"

#include "th01/session.h"

#include "core/audio/device.h"
#include "core/audio/live.h"
#include "core/base/assert.h"

#include <string.h>

#define M_TICK_FRAMES 800
#define M_QUEUE_FRAMES (M_TICK_FRAMES * 4)

typedef struct {
    AUDIO_LIVE *input;
    MDRV_FRAME raw[M_TICK_FRAMES];
    float buses[2][M_TICK_FRAMES * 2];
    float previous_input[2][2];
    float previous_output[2][2];
} M_OUTPUT;

static MDRV *m_Driver;
static M_OUTPUT *m_Output;
static MUSIC_ID m_Song;
static MUSIC m_Music;

const MUSIC *const g_Music = &m_Music;

static RESULT M_CreateOutput(const ALLOCATOR *const allocator)
{
    const AUDIO_GROUP groups[] = { AUDIO_GROUP_MUSIC, AUDIO_GROUP_EFFECTS };
    AUDIO_LIVE *input = nullptr;
    MUST(AudioLive_Create(groups, 2, M_QUEUE_FRAMES, &input));
    m_Output = Allocator_AllocZ(allocator, sizeof(*m_Output));
    m_Output->input = input;
    return OK;
}

RESULT Audio_InitDriver(
    const ALLOCATOR *const allocator, const MDRV_MUSIC *const songs,
    const size_t song_count, const MDRV_EFFECTS *const effects)
{
    m_Output = nullptr;
    memset(&m_Music, 0, sizeof(m_Music));
    MUST(Mdrv_Init(songs, song_count, effects, 8, 8, allocator, &m_Driver));
    if (Audio_IsInitialized()) {
        Result_Log(M_CreateOutput(allocator), LOG_LEVEL_WARNING);
    }
    return OK;
}

void Audio_ShutdownDriver(void)
{
    if (m_Output != nullptr) {
        AudioLive_Free(m_Output->input);
    }
    m_Output = nullptr;
    m_Driver = nullptr;
}

void Audio_Advance(void)
{
    M_OUTPUT *const output = m_Output;
    if (output == nullptr) {
        Mdrv_Render(m_Driver, nullptr, M_TICK_FRAMES);
        return;
    }
    Mdrv_Render(m_Driver, output->raw, M_TICK_FRAMES);
    for (size_t i = 0; i < M_TICK_FRAMES; i++) {
        const int32_t *const components[] = {
            output->raw[i].music,
            output->raw[i].effects,
        };
        for (size_t bus = 0; bus < 2; bus++) {
            for (size_t channel = 0; channel < 2; channel++) {
                const float input = (float)components[bus][channel] / 65536.0f;
                const float filtered = input
                    - output->previous_input[bus][channel]
                    + 0.99738543f * output->previous_output[bus][channel];
                output->previous_input[bus][channel] = input;
                output->previous_output[bus][channel] = filtered;
                output->buses[bus][i * 2 + channel] = filtered;
            }
        }
    }
    const float *const buses[] = { output->buses[0], output->buses[1] };
    if (!Result_Log(
            AudioLive_Submit(output->input, buses, M_TICK_FRAMES),
            LOG_LEVEL_ERROR)) {
        LOG_FATAL("TH01 audio submission failed");
    }
}

static bool M_IsMusicOn(void)
{
    return g_Session->settings.music != SETTINGS_MUSIC_OFF;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    m_Song = song;
}

void Audio_StartSong(void)
{
    if (M_IsMusicOn()) {
        Audio_ForceStartSong();
    }
}

void Audio_FadeSong(const uint8_t speed)
{
    if (M_IsMusicOn()) {
        Audio_ForceFadeSong(speed);
    }
}

void Audio_StopSong(void)
{
    if (M_IsMusicOn()) {
        Audio_ForceStopSong();
    }
}

void Audio_PlayEffect(const SOUND_EFFECT id)
{
    if (M_IsMusicOn()) {
        Mdrv_Effect(m_Driver, (uint16_t)id);
    }
}

void Audio_ForceStartSong(void)
{
    m_Music.song = m_Song;
    m_Music.play_count++;
    Mdrv_Play(m_Driver, m_Song);
}

void Audio_ForceFadeSong(const uint8_t speed)
{
    ASSERT(speed != 0 && speed < 128);
    Mdrv_Fade(m_Driver, speed);
}

void Audio_ForceStopSong(void)
{
    Mdrv_Stop(m_Driver);
}
