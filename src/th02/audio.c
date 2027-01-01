#include "th02/audio.h"

#include "core/audio.h"
#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "midi/mmd.h"
#include "midi/session.h"
#include "midi/song.h"

#include <string.h>

#define M_TIMER_A_PERIOD 737280
#define M_SAMPLE_PERIOD 832
// Is the measure length that th02 passes to MMD's GET_MEASURE.
#define M_MIDI_MEASURE_TICKS 192
// Is how often MMD steps its fade, in its ticks.
#define M_MIDI_FADE_TICKS 8
// Is the fade volume, of PMD and MMD alike, that reports the fade as done.
#define M_FADED 255

typedef struct {
    uint32_t phase;
    uint8_t timer_a;
    uint8_t volume;
    uint8_t speed;
} M_FADE;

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
    PMD_OUTPUT *output;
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
    // Is set while the music plays on MIDI, as snd_midi_active is.
    bool midi;
} m_Music;

// Plays MMD songs as MMD.COM 2.2f does; the addresses below are offsets in
// MMD.COM. Loads only pick the song and leave the playing one running.
static struct {
    const MIDI_ASSETS *songs;
    MIDI_SESSION *session;
    // Is the song in MMD's buffer, which the next start plays.
    const MIDI_SONG *loaded;
    // Counts the 48 kHz frames rendered since Audio_InitMidi.
    uint64_t frames;
    // Is the playing song's ticks per quarter note.
    uint16_t quarter;
    // Counts the song's ticks up to the last fade step, as 0xcd1 does.
    uint64_t ticks;
    // Is MMD's fade volume at 0xcce, which GET_VOLUME returns.
    uint8_t volume;
    // Is MMD's fade speed at 0xccf.
    uint8_t speed;
    bool playing;
} m_Midi;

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

// Steps MMD's fade at 0x4d1: at bit 7 the volume reads 0xFF and MMD stops
// its timer. Until then each channel's volume is its own less the fade.
static void M_StepMidiFade(void)
{
    if (m_Midi.speed == 0) {
        return;
    }
    m_Midi.volume += m_Midi.speed;
    if ((m_Midi.volume & 0x80) != 0) {
        m_Midi.volume = M_FADED;
        m_Midi.speed = 0;
        m_Midi.playing = false;
        MidiSession_Stop(m_Midi.session);
        return;
    }
    MidiSession_Attenuate(m_Midi.session, m_Midi.volume);
}

static void M_AdvanceMidi(const uint64_t frames)
{
    m_Midi.frames += frames;
    if (m_Midi.session == nullptr || !IS_OK(m_AudioClock.error)) {
        return;
    }
    MidiSession_Advance(m_Midi.session, m_Midi.frames * 62500 / 3);
    // A synth that fails to render fails the tick.
    if (m_Music.midi && MidiSession_HasFailed(m_Midi.session)) {
        m_AudioClock.error = FAIL("the MIDI synth failed");
        return;
    }
    if (!m_Midi.playing) {
        return;
    }
    // A mod's song counts its own ticks; MMD's fade and measure count 48 to
    // the quarter.
    const uint64_t ticks = MidiSession_GetTicks(m_Midi.session)
        * MIDI_MMD_TICKS_PER_QUARTER / m_Midi.quarter;
    const uint64_t fade_ticks = M_MIDI_FADE_TICKS;
    uint64_t steps = ticks / fade_ticks - m_Midi.ticks / fade_ticks;
    m_Midi.ticks = ticks;
    for (; steps > 0 && m_Midi.playing; steps--) {
        M_StepMidiFade();
    }
}

static void M_Render(uint64_t samples)
{
    M_AdvanceMidi(samples);
    while (samples != 0 && IS_OK(m_AudioClock.error)) {
        const uint32_t count =
            samples > UINT32_MAX ? UINT32_MAX : (uint32_t)samples;
        m_AudioClock.error =
            PmdOutput_Render(m_AudioClock.output, m_AudioClock.pmd, count);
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

static bool M_Failed(void)
{
    return !IS_OK(m_AudioClock.error);
}

static RESULT M_TakeError(void)
{
    const RESULT error = m_AudioClock.error;
    memset(&m_AudioClock.error, 0, sizeof(m_AudioClock.error));
    return error;
}

RESULT Audio_Begin(const INPUT_TIME_SAMPLE *const samples, const size_t count)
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
            return M_TakeError();
        }
        m_AudioClock.initialized = true;
    }
    M_AdvanceKind(INPUT_TIME_FRAME);
    return M_TakeError();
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

RESULT Audio_End(void)
{
    if (m_AudioClock.active) {
        M_AdvanceKind(INPUT_TIME_FRAME);
    } else if (m_AudioClock.pmd != nullptr) {
        M_AdvanceFade(&m_Music.fade, (uint64_t)800 * M_SAMPLE_PERIOD);
        M_Render(800);
    }
    return M_TakeError();
}

void Audio_InitMidi(
    const MIDI_ASSETS *const songs, const MIDI_SETTINGS *const settings,
    VFS *const files)
{
    MidiSession_Destroy(m_Midi.session);
    memset(&m_Midi, 0, sizeof(m_Midi));
    m_Midi.songs = songs;
    if (songs != nullptr) {
        m_Midi.session = MidiSession_Create(
            settings, files, nullptr, "MIDI music plays on FM",
            &g_HeapAllocator);
    }
}

bool Audio_IsMidiPossible(void)
{
    return m_Midi.session != nullptr && !MidiSession_HasFailed(m_Midi.session)
        && Audio_IsInitialized();
}

static bool M_OpenMidi(void)
{
    return Audio_IsMidiPossible()
        && Result_Ignore(MidiSession_Open(m_Midi.session));
}

static void M_SetMusic(const SETTINGS_MUSIC music)
{
    m_Music.on = music != SETTINGS_MUSIC_OFF;
    m_Music.midi = music == SETTINGS_MUSIC_MIDI && m_AudioClock.pmd != nullptr
        && M_OpenMidi();
}

void Audio_InitMusic(
    PMD *const pmd, PMD_OUTPUT *const output, const MUSIC_ASSETS *const songs,
    const SETTINGS_MUSIC music)
{
    Result_Ignore(m_AudioClock.error);
    memset(&m_AudioClock, 0, sizeof(m_AudioClock));
    m_AudioClock.pmd = pmd;
    m_AudioClock.output = output;
    memset(&m_Music, 0, sizeof(m_Music));
    m_Music.songs = songs;
    if (m_Midi.session != nullptr) {
        MidiSession_Stop(m_Midi.session);
    }
    m_Midi.loaded = nullptr;
    m_Midi.playing = false;
    m_Midi.volume = m_Midi.speed = 0;
    M_SetMusic(music);
}

void Audio_LoadFmSong(const MUSIC_ID song)
{
    if (m_AudioClock.pmd != nullptr && !M_Failed()) {
        M_AdvanceKind(INPUT_TIME_LOAD);
        M_MuteFade(&m_Music.fade);
        m_Music.loaded = true;
        Pmd_SetSong(m_AudioClock.pmd, m_Music.songs->songs[song]);
    }
}

void Audio_LoadMidiSong(const MUSIC_ID song)
{
    if (!Audio_IsMidiPossible()) {
        Audio_LoadFmSong(song);
    } else if (m_AudioClock.pmd != nullptr && !M_Failed()) {
        M_AdvanceKind(INPUT_TIME_LOAD);
        m_Midi.loaded = m_Midi.songs->songs[song];
    }
}

void Audio_LoadSong(const MUSIC_ID song)
{
    if (m_Music.midi) {
        Audio_LoadMidiSong(song);
    } else {
        Audio_LoadFmSong(song);
    }
}

// Plays the loaded song as MMD's PLAY at 0x24a, which clears the fade.
static void M_PlayMidi(void)
{
    m_Midi.volume = m_Midi.speed = 0;
    m_Midi.ticks = 0;
    m_Midi.quarter = MidiSong_GetTicksPerQuarter(m_Midi.loaded);
    m_Midi.playing = true;
    MidiSession_SetSong(m_Midi.session, m_Midi.loaded);
    MidiSession_Play(m_Midi.session);
}

void Audio_PlayMidiInit(void)
{
    if (!Audio_IsMidiPossible() || m_AudioClock.pmd == nullptr || M_Failed()) {
        return;
    }
    M_AdvanceKind(INPUT_TIME_LOAD);
    m_Midi.loaded = m_Midi.songs->init;
    if (m_Music.on) {
        M_AdvanceKind(INPUT_TIME_START);
        if (m_Music.midi) {
            M_PlayMidi();
        }
    }
}

void Audio_StartSong(void)
{
    if (m_AudioClock.pmd == nullptr || M_Failed()) {
        return;
    }
    const bool loaded =
        m_Music.midi ? m_Midi.loaded != nullptr : m_Music.loaded;
    if (!m_Music.on || !loaded) {
        Audio_StopSong();
        return;
    }
    M_AdvanceKind(INPUT_TIME_START);
    if (m_Music.midi) {
        M_PlayMidi();
        return;
    }
    M_ClearFade(&m_Music.fade);
    Pmd_Start(m_AudioClock.pmd);
}

void Audio_StopSong(void)
{
    if (m_AudioClock.pmd == nullptr) {
        return;
    }
    M_AdvanceKind(INPUT_TIME_STOP);
    if (m_Music.midi) {
        m_Midi.playing = false;
        MidiSession_Stop(m_Midi.session);
        return;
    }
    M_MuteFade(&m_Music.fade);
    Pmd_Stop(m_AudioClock.pmd);
}

void Audio_SwitchSong(const MUSIC_ID song)
{
    if (m_Music.on) {
        Audio_StopSong();
    }
    Audio_LoadSong(song);
    Audio_StartSong();
}

void Audio_FadeSong(const int8_t speed)
{
    ASSERT(speed > 0);
    if (m_AudioClock.pmd == nullptr || !m_Music.on) {
        return;
    }
    if (m_Music.midi) {
        m_Midi.speed = (uint8_t)speed;
        return;
    }
    m_Music.fade.speed = (uint8_t)speed;
    Pmd_Fade(m_AudioClock.pmd, speed);
}

bool Audio_IsSongFaded(void)
{
    if (m_AudioClock.pmd == nullptr) {
        return true;
    }
    const uint8_t volume = m_Music.midi ? m_Midi.volume : m_Music.fade.volume;
    return volume == M_FADED;
}

uint16_t Audio_GetSongMeasure(void)
{
    if (m_AudioClock.pmd == nullptr || !m_Music.on) {
        return 0;
    }
    M_AdvanceKind(INPUT_TIME_MEASURE);
    if (m_Music.midi) {
        return (uint16_t)MIN(m_Midi.ticks / M_MIDI_MEASURE_TICKS, UINT16_MAX);
    }
    return Pmd_GetMeasure(m_AudioClock.pmd);
}

bool Audio_IsMusicOn(void)
{
    return m_Music.on;
}

void Audio_RestartMusic(const SETTINGS_MUSIC music)
{
    Audio_StopSong();
    M_SetMusic(music);
    if (m_Music.on) {
        Audio_StartSong();
    }
}

static const struct {
    uint8_t priority[33];
    uint8_t hold[33];
} m_Rules = {
    .priority = {
        0,  0,  32, 9, 2, 16, 5, 6, 48, 8, 9, 5, 16, 10, 17, 12, 32,
        32, 16, 0,  0, 0, 0,  0, 0, 0,  0, 0, 0, 0,  0,  0,  0,
    },
    .hold = {
        0,  0,  36, 16, 4, 16, 8, 10, 48, 80, 24, 17, 11, 4, 80, 16, 48,
        74, 32, 0,  0,  0, 0,  0, 0,  0,  0,  0,  0,  0,  0, 0,  0,
    },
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

void Audio_PlayEffect(const AUDIO_EFFECT id)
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
        const RESULT result = Pmd_PlayEffect(m_Pmd, m_Playing);
        if (!IS_OK(result)) {
            LOG_FATAL("PMD: %s", result.message);
        }
    }
    m_Frame++;
    if (m_Rules.hold[m_Playing] < m_Frame) {
        Audio_ResetEffects();
    }
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
    Audio_ResetEffects();
    Audio_PlayEffect(id);
    Audio_UpdateEffects();
}
