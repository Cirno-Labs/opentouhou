#include "th01/audio.h"

#include "th01/session.h"

#include "core/audio/device.h"
#include "core/audio/live.h"
#include "core/base/assert.h"

#include <string.h>

#define M_SAMPLE_RATE 48000
#define M_NANOSECONDS 1000000000
#define M_BLOCK_FRAMES 800
#define M_QUEUE_FRAMES (M_BLOCK_FRAMES * 4)

typedef struct {
    AUDIO_LIVE *input;
    MDRV_FRAME raw[M_BLOCK_FRAMES];
    float buses[2][M_BLOCK_FRAMES * 2];
    float previous_input[2][2];
    float previous_output[2][2];
} M_OUTPUT;

static MDRV *m_Driver;
static M_OUTPUT *m_Output;
static MUSIC_ID m_Song;
static uint64_t m_Elapsed;
static uint64_t m_Rendered;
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
    const ALLOCATOR *const allocator, const MDRV_SONG *const songs,
    const size_t song_count, const MDRV_EFFECTS *const effects)
{
    m_Output = nullptr;
    m_Elapsed = 0;
    m_Rendered = 0;
    memset(&m_Music, 0, sizeof(m_Music));
    MUST(Mdrv_Create(songs, song_count, effects, 8, 8, allocator, &m_Driver));
    if (Audio_IsInitialized()) {
        Result_Log(M_CreateOutput(allocator), LOG_LEVEL_WARNING);
    }
    return OK;
}

void Audio_ShutdownDriver(void)
{
    if (m_Output != nullptr) {
        AudioLive_Destroy(m_Output->input);
    }
    m_Output = nullptr;
    m_Driver = nullptr;
}

static RESULT M_Render(const size_t frames)
{
    M_OUTPUT *const output = m_Output;
    if (output == nullptr) {
        Mdrv_Render(m_Driver, nullptr, frames);
        return OK;
    }
    Mdrv_Render(m_Driver, output->raw, frames);
    for (size_t i = 0; i < frames; i++) {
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
    return AudioLive_Submit(output->input, buses, (uint32_t)frames);
}

RESULT Audio_Advance(const uint64_t elapsed_nanoseconds)
{
    FAIL_IF(elapsed_nanoseconds < m_Elapsed, "TH01 audio time moved backward");
    m_Elapsed = elapsed_nanoseconds;
    const uint64_t target = elapsed_nanoseconds / M_NANOSECONDS * M_SAMPLE_RATE
        + elapsed_nanoseconds % M_NANOSECONDS * M_SAMPLE_RATE / M_NANOSECONDS;
    while (m_Rendered < target) {
        const uint64_t remaining = target - m_Rendered;
        const size_t frames =
            remaining < M_BLOCK_FRAMES ? (size_t)remaining : M_BLOCK_FRAMES;
        m_Rendered += frames;
        MUST(M_Render(frames));
    }
    return OK;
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

void Audio_FadeSong(const int8_t speed)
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

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    if (M_IsMusicOn()) {
        Mdrv_PlayEffect(m_Driver, (uint16_t)id);
    }
}

void Audio_ForceStartSong(void)
{
    m_Music.song = m_Song;
    m_Music.play_count++;
    Mdrv_Play(m_Driver, m_Song);
}

void Audio_ForceFadeSong(const int8_t speed)
{
    ASSERT(speed > 0);
    Mdrv_Fade(m_Driver, (uint8_t)speed);
}

void Audio_ForceStopSong(void)
{
    Mdrv_Stop(m_Driver);
}
