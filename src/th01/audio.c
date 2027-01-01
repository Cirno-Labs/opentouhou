#include "th01/audio.h"

#include "th01/session.h"

#include "core/audio/device.h"
#include "core/audio/live.h"
#include "core/base/assert.h"
#include "core/base/memory.h"
#include "midi/session.h"
#include "pc98/dc_filter.h"
#include "pc98/midi_override.h"

#include <string.h>

#define M_SAMPLE_RATE 48000
#define M_NANOSECONDS 1000000000
#define M_BLOCK_FRAMES 800
#define M_PRIME_FRAMES (M_BLOCK_FRAMES * 2)

// A fade step waits interval ticks of Timer B at the driver's default 0xd0.
#define M_FADE_TICK_SECONDS (48.0f * 1152 / 7987200)

typedef struct {
    AUDIO_LIVE *input;
    MDRV_FRAME raw[M_BLOCK_FRAMES];
    float buses[2][M_BLOCK_FRAMES * 2];
    DC_FILTER filters[2][2];
} M_OUTPUT;

static MDRV *m_Driver;
static M_OUTPUT *m_Output;
static MUSIC_ID m_Song;
static uint64_t m_Elapsed;
static uint64_t m_Rendered;
static MUSIC m_Music;

// Plays the mod songs while MIDI is open.
static MIDI_SESSION *m_Midi;

// Is set while the playing song is a mod's .mid.
static bool m_MidiSong;

const MUSIC *const g_Music = &m_Music;

static RESULT M_CreateOutput(const ALLOCATOR *const allocator)
{
    const AUDIO_GROUP groups[] = { AUDIO_GROUP_MUSIC, AUDIO_GROUP_EFFECTS };
    AUDIO_LIVE *input = nullptr;
    MUST(AudioLive_Create(
        groups, 2, AUDIO_LIVE_CAPACITY_FRAMES, M_PRIME_FRAMES, &input));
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
                DC_FILTER *const filter = &output->filters[bus][channel];
                output->buses[bus][i * 2 + channel] =
                    DcFilter_Apply(filter, input);
            }
        }
    }
    const float *const buses[] = { output->buses[0], output->buses[1] };
    return AudioLive_Submit(output->input, buses, (uint32_t)frames);
}

void Audio_InitMidi(const MIDI_SETTINGS *const settings, VFS *const files)
{
    MidiSession_Destroy(m_Midi);
    m_Midi = nullptr;
    m_MidiSong = false;
    if (settings != nullptr && Audio_IsInitialized()) {
        m_Midi = MidiOverride_Create(settings, files, &g_HeapAllocator);
    }
}

RESULT Audio_Advance(const uint64_t elapsed_nanoseconds)
{
    FAIL_IF(elapsed_nanoseconds < m_Elapsed, "TH01 audio time moved backward");
    m_Elapsed = elapsed_nanoseconds;
    if (m_Midi != nullptr) {
        MidiSession_Advance(m_Midi, elapsed_nanoseconds);
    }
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
    m_MidiSong = false;
    if (m_Midi != nullptr) {
        MidiSession_Stop(m_Midi);
    }
    if (g_Session->settings.music == SETTINGS_MUSIC_MIDI && m_Midi != nullptr) {
        const char *const name = Data_GetMusicPath(m_Song);
        const RESULT result = MidiOverride_Load(m_Midi, name);
        Result_Log(result, LOG_LEVEL_WARNING);
        m_MidiSong = MidiSession_GetSong(m_Midi) != nullptr;
    }
    if (m_MidiSong) {
        MidiSession_Play(m_Midi);
    } else {
        Mdrv_Play(m_Driver, m_Song);
    }
}

void Audio_ForceFadeSong(const int8_t speed)
{
    ASSERT(speed > 0);
    if (m_MidiSong) {
        MidiSession_FadeOut(m_Midi, 127 * speed * M_FADE_TICK_SECONDS);
    } else {
        Mdrv_Fade(m_Driver, (uint8_t)speed);
    }
}

void Audio_ForceStopSong(void)
{
    if (m_Midi != nullptr) {
        MidiSession_Stop(m_Midi);
    }
    m_MidiSong = false;
    Mdrv_Stop(m_Driver);
}
