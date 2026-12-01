#include "th02/audio.h"

#include "core/audio/live.h"
#include "core/base/assert.h"

#include <string.h>

#define M_BLOCK_FRAMES 800
#define M_QUEUE_FRAMES (M_BLOCK_FRAMES * 4)
#define M_TIMER_A_PERIOD 737280
#define M_SAMPLE_PERIOD 832

typedef struct {
    uint32_t phase;
    uint8_t timer_a;
    uint8_t volume;
    uint8_t speed;
} M_FADE;

struct GAME_AUDIO {
    AUDIO_LIVE *input;
    OPNA_FRAME raw[M_BLOCK_FRAMES];
    float samples[M_BLOCK_FRAMES * 2];
    float previous_input[2];
    float previous_output[2];
};

RESULT Audio_Prepare(const ALLOCATOR *const allocator, GAME_AUDIO **const out)
{
    *out = nullptr;
    const AUDIO_GROUP group = AUDIO_GROUP_MUSIC;
    AUDIO_LIVE *input = nullptr;
    MUST(AudioLive_Create(&group, 1, M_QUEUE_FRAMES, &input));
    GAME_AUDIO *const output = Allocator_AllocZ(allocator, sizeof(*output));
    output->input = input;
    *out = output;
    return OK;
}

static RESULT M_RenderOutput(
    GAME_AUDIO *const output, PMD *const pmd, size_t frames)
{
    if (output == nullptr) {
        Pmd_Render(pmd, nullptr, frames);
        return OK;
    }
    while (frames != 0) {
        const size_t count = frames < M_BLOCK_FRAMES ? frames : M_BLOCK_FRAMES;
        Pmd_Render(pmd, output->raw, count);
        for (size_t i = 0; i < count; i++) {
            const OPNA_FRAME *const raw = &output->raw[i];
            const int32_t ssg = raw->ssg[0] + raw->ssg[1] + raw->ssg[2];
            for (size_t channel = 0; channel < 2; channel++) {
                const float input =
                    (float)(raw->fm_rhythm[channel] + ssg) / 65536.0f;
                const float filtered = input - output->previous_input[channel]
                    + 0.99738543f * output->previous_output[channel];
                output->previous_input[channel] = input;
                output->previous_output[channel] = filtered;
                output->samples[i * 2 + channel] = filtered;
            }
        }
        const float *const samples[] = { output->samples };
        MUST(AudioLive_Submit(output->input, samples, (uint32_t)count));
        frames -= count;
    }
    return OK;
}

void Audio_Free(GAME_AUDIO *const output)
{
    if (output != nullptr) {
        AudioLive_Free(output->input);
        output->input = nullptr;
    }
}

static void M_ClearFade(M_FADE *const fade)
{
    fade->timer_a = fade->volume = fade->speed = 0;
}

static void M_MuteFade(M_FADE *const fade)
{
    fade->volume = 255;
    fade->speed = 0;
}

static void M_AdvanceFade(M_FADE *const fade, const uint64_t units)
{
    const uint64_t time = fade->phase + units;
    uint64_t overflows = time / M_TIMER_A_PERIOD;
    fade->phase = (uint32_t)(time % M_TIMER_A_PERIOD);
    while (overflows-- != 0) {
        fade->timer_a++;
        if ((fade->timer_a & 7) == 0 && fade->speed != 0) {
            const unsigned volume = (unsigned)fade->volume + fade->speed;
            if (volume > 255) {
                fade->volume = 255;
                fade->speed = 0;
            } else {
                fade->volume = (uint8_t)volume;
            }
        }
    }
}

static struct {
    PMD *pmd;
    GAME_AUDIO *output;
    const INPUT_TIME_SAMPLE *samples;
    size_t count;
    uint32_t ordinals[INPUT_TIME_KIND_COUNT];
    uint32_t effect_ordinal;
    uint64_t origin;
    uint64_t rendered;
    uint64_t faded;
    bool initialized;
    bool active;
    RESULT error;
} m_AudioClock;

static struct {
    const MUSIC_ASSETS *songs;
    M_FADE fade;
    bool loaded;
    bool on;
} m_Music;

static bool M_Sample(const uint32_t key, uint64_t *const out)
{
    for (size_t i = 0; i < m_AudioClock.count; i++) {
        if (m_AudioClock.samples[i].key == key) {
            *out = m_AudioClock.samples[i].microseconds;
            return true;
        }
    }
    return false;
}

static void M_Render(uint64_t samples)
{
    while (samples != 0 && IS_OK(m_AudioClock.error)) {
        const uint32_t count =
            samples > UINT32_MAX ? UINT32_MAX : (uint32_t)samples;
        m_AudioClock.error =
            M_RenderOutput(m_AudioClock.output, m_AudioClock.pmd, count);
        samples -= count;
    }
}

static void M_Advance(const uint64_t time)
{
    if (time < m_AudioClock.origin) {
        if (IS_OK(m_AudioClock.error)) {
            m_AudioClock.error = FAIL("Music clock precedes its origin");
        }
        return;
    }
    const uint64_t elapsed = time - m_AudioClock.origin;
    // Timer A runs on the time itself, not on whole samples: the volume
    // query sees an overflow due a fraction of a sample earlier.
    const uint64_t units = elapsed / 1000 * (48 * M_SAMPLE_PERIOD)
        + elapsed % 1000 * (48 * M_SAMPLE_PERIOD) / 1000;
    if (units > m_AudioClock.faded) {
        M_AdvanceFade(&m_Music.fade, units - m_AudioClock.faded);
        m_AudioClock.faded = units;
    }
    const uint64_t target = elapsed / 1000 * 48 + elapsed % 1000 * 48 / 1000;
    if (target > m_AudioClock.rendered) {
        M_Render(target - m_AudioClock.rendered);
        m_AudioClock.rendered = target;
    }
}

static void M_AdvanceKind(const INPUT_TIME_KIND kind)
{
    if (!m_AudioClock.active) {
        return;
    }
    uint64_t time;
    const uint32_t key =
        m_AudioClock.ordinals[kind]++ * INPUT_TIME_KIND_COUNT + kind;
    if (M_Sample(key, &time) || M_Sample(INPUT_TIME_FRAME, &time)) {
        M_Advance(time);
    }
}

void Audio_Begin(const INPUT_TIME_SAMPLE *const samples, const size_t count)
{
    m_AudioClock.samples = samples;
    m_AudioClock.count = count;
    memset(m_AudioClock.ordinals, 0, sizeof(m_AudioClock.ordinals));
    m_AudioClock.effect_ordinal = 0;
    uint64_t frame;
    m_AudioClock.active =
        m_AudioClock.pmd != nullptr && M_Sample(INPUT_TIME_FRAME, &frame);
    if (m_AudioClock.active && !m_AudioClock.initialized) {
        if (!M_Sample(INPUT_TIME_ORIGIN, &m_AudioClock.origin)) {
            if (IS_OK(m_AudioClock.error)) {
                m_AudioClock.error = FAIL("Music clock has no origin");
            }
            return;
        }
        m_AudioClock.initialized = true;
    }
    M_AdvanceKind(INPUT_TIME_FRAME);
}

static void M_Effect(PMD *const pmd)
{
    if (!m_AudioClock.active || pmd != m_AudioClock.pmd) {
        return;
    }
    uint64_t time;
    const uint32_t ordinal = m_AudioClock.effect_ordinal++;
    if (M_Sample(INPUT_TIME_EFFECT_ENTRY_KEY + ordinal, &time)
        || M_Sample(INPUT_TIME_EFFECT_KEY + ordinal, &time)) {
        M_Advance(time);
    }
}

void Audio_End(void)
{
    if (m_AudioClock.active) {
        M_AdvanceKind(INPUT_TIME_FRAME);
    } else if (m_AudioClock.pmd != nullptr) {
        M_AdvanceFade(&m_Music.fade, (uint64_t)800 * M_SAMPLE_PERIOD);
        M_Render(800);
    }
}

bool Audio_Failed(void)
{
    return !IS_OK(m_AudioClock.error);
}

RESULT Audio_TakeError(void)
{
    const RESULT error = m_AudioClock.error;
    memset(&m_AudioClock.error, 0, sizeof(m_AudioClock.error));
    return error;
}

void Audio_InitMusic(
    PMD *const pmd, GAME_AUDIO *const output, const MUSIC_ASSETS *const songs,
    const bool on)
{
    Result_Ignore(m_AudioClock.error);
    memset(&m_AudioClock, 0, sizeof(m_AudioClock));
    m_AudioClock.pmd = pmd;
    m_AudioClock.output = output;
    memset(&m_Music, 0, sizeof(m_Music));
    m_Music.songs = songs;
    m_Music.on = on;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    if (m_AudioClock.pmd != nullptr && !Audio_Failed()) {
        M_AdvanceKind(INPUT_TIME_LOAD);
        M_MuteFade(&m_Music.fade);
        m_Music.loaded = true;
        Pmd_Load(m_AudioClock.pmd, m_Music.songs->songs[song]);
    }
}

void Audio_StartSong(void)
{
    if (m_AudioClock.pmd == nullptr || Audio_Failed()) {
        return;
    }
    if (m_Music.on && m_Music.loaded) {
        M_AdvanceKind(INPUT_TIME_START);
        M_ClearFade(&m_Music.fade);
        Pmd_Start(m_AudioClock.pmd);
    } else {
        Audio_StopSong();
    }
}

void Audio_StopSong(void)
{
    if (m_AudioClock.pmd != nullptr) {
        M_AdvanceKind(INPUT_TIME_STOP);
        M_MuteFade(&m_Music.fade);
        Pmd_Stop(m_AudioClock.pmd);
    }
}

void Audio_SwitchSong(const MUSIC_ID song)
{
    if (m_Music.on) {
        Audio_StopSong();
    }
    Audio_LoadSong(song);
    Audio_StartSong();
}

void Audio_FadeSong(const uint8_t speed)
{
    ASSERT(speed != 0 && speed < 128);
    if (m_AudioClock.pmd != nullptr && m_Music.on) {
        m_Music.fade.speed = speed;
        Pmd_Fade(m_AudioClock.pmd, (int8_t)speed);
    }
}

bool Audio_IsSongFaded(void)
{
    return m_AudioClock.pmd == nullptr || m_Music.fade.volume == 255;
}

uint16_t Audio_GetSongMeasure(void)
{
    if (m_AudioClock.pmd == nullptr || !m_Music.on) {
        return 0;
    }
    M_AdvanceKind(INPUT_TIME_MEASURE);
    return Pmd_Measure(m_AudioClock.pmd);
}

bool Audio_IsMusicOn(void)
{
    return m_Music.on;
}

void Audio_RestartMusic(const bool on)
{
    Audio_StopSong();
    m_Music.on = on;
    if (on) {
        Audio_StartSong();
    }
}

static const struct {
    uint8_t priority[33];
    uint8_t hold[33];
} m_Rules = {
    .priority = { 0,  0,  32, 9, 2, 16, 5, 6, 48, 8, 9, 5, 16, 10, 17, 12, 32,
                  32, 16, 0,  0, 0, 0,  0, 0, 0,  0, 0, 0, 0,  0,  0,  0 },
    .hold = { 0,  0,  36, 16, 4, 16, 8, 10, 48, 80, 24, 17, 11, 4, 80, 16, 48,
              74, 32, 0,  0,  0, 0,  0, 0,  0,  0,  0,  0,  0,  0, 0,  0 },
};

static PMD *m_Pmd;
static uint8_t m_Playing = 255;
static uint8_t m_Frame;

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

void Audio_PlayEffect(const SOUND_EFFECT id)
{
    if (m_Pmd == nullptr) {
        return;
    }
    ASSERT(id >= 0 && id < 33);
    if (m_Playing == 255) {
        m_Playing = (uint8_t)id;
    } else if (m_Rules.priority[m_Playing] <= m_Rules.priority[id]) {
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
        M_Effect(m_Pmd);
        Pmd_Effect(m_Pmd, m_Playing);
    }
    m_Frame++;
    if (m_Rules.hold[m_Playing] < m_Frame) {
        Audio_ResetEffects();
    }
}

void Audio_ForceEffect(const SOUND_EFFECT id)
{
    Audio_ResetEffects();
    Audio_PlayEffect(id);
    Audio_UpdateEffects();
}
