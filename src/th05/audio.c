#include "th05/audio.h"

#include "th05/assets/loaders/data.h"
#include "th05/beeper.h"

#include "core/audio/device.h"
#include "core/audio/live.h"
#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "midi/session.h"
#include "pc98/midi_override.h"
#include "pc98/pmd/output.h"

#include <stdio.h>
#include <string.h>

#define M_BLOCK_FRAMES 800
#define M_SAMPLE_UNITS 832
#define M_UNITS_PER_SECOND UINT64_C(39936000)
#define M_NANOSECONDS UINT64_C(1000000000)

typedef struct {
    char path[18];
    PMD_SONG *song;
    PMD_EFFECTS *effects;
    uint8_t *beep;
    size_t beep_size;
} RESOURCE;

typedef ARRAY(RESOURCE) RESOURCES;

typedef struct {
    VFS *files;
    const char *prefix;
    RESULT result;
} LOAD_CONTEXT;

static AUDIO m_Audio;
const AUDIO *const g_Audio = &m_Audio;

static struct {
    ARENA arena;
    RESOURCES resources;
    PMD *pmd;
    PMD_OUTPUT *output;
    AUDIO_LIVE *beep_output;
    uint64_t rendered;
    uint64_t elapsed;
    PMD_BOARD board;
    PROGRAM_KIND program;
    uint8_t playing;
    uint8_t frame;
    bool clock8;
    bool process;
    bool started;
    // Is set while the loaded song is a mod's .mid.
    bool midi_song;
} m_Driver;

// Plays the mod songs while MIDI is open.
static MIDI_SESSION *m_Midi;

static const char *const m_SongNames[MUSIC_COUNT] = {
    "op",    "st00",  "st00b", "st01", "st01b", "st02",  "st02b", "st03",
    "st03b", "st03c", "st03d", "st04", "st04b", "st05",  "st05b", "st06",
    "st06b", "ed00",  "ed01",  "ed02", "exed",  "staff", "name",  "logo",
};

static const uint8_t m_Priorities[17] = {
    0, 0, 32, 16, 2, 18, 18, 64, 16, 17, 2, 18, 32, 32, 32, 32, 0,
};

static const uint8_t m_Durations[17] = {
    0, 0, 36, 16, 4, 16, 8, 48, 80, 17, 4, 11, 80, 80, 80, 32, 0,
};

static RESULT M_LoadResource(
    LOAD_CONTEXT *const context, const char *const name)
{
    const char *const extension = strrchr(name, '.');
    if (extension == nullptr) {
        return OK;
    }
    const bool song = Str_EqualIgnoreCase(extension, ".m")
        || Str_EqualIgnoreCase(extension, ".m2");
    const bool effects = Str_EqualIgnoreCase(extension, ".efc");
    const bool beep = Str_EqualIgnoreCase(extension, ".efs");
    if (!song && !effects && !beep) {
        return OK;
    }
    FAIL_IF(
        extension == name || extension - name > 8 || strlen(extension) > 4,
        "Invalid TH05 sound name %s", name);
    RESOURCE resource = {};
    snprintf(
        resource.path, sizeof(resource.path), "%s/%s", context->prefix, name);
    READER reader;
    MUST(Vfs_Open(context->files, resource.path, VFS_IN_MEMORY, &reader));
    const ALLOCATOR *const allocator = Arena_Allocator(&m_Driver.arena);
    RESULT result;
    if (song) {
        result = PmdData_LoadSong(&reader, allocator, &resource.song);
    } else if (effects) {
        result = PmdData_LoadEffects(&reader, allocator, &resource.effects);
    } else {
        resource.beep_size = Reader_Remaining(&reader);
        resource.beep =
            Reader_ReadAlloc(&reader, resource.beep_size, allocator);
        result = Reader_Result(&reader);
    }
    Reader_Close(&reader);
    MUST(result, "%s", resource.path);
    Array_Append(&m_Driver.resources, resource);
    return OK;
}

static void M_Visit(void *const user, const char *const name)
{
    LOAD_CONTEXT *const context = user;
    if (IS_OK(context->result)) {
        context->result = M_LoadResource(context, name);
    }
}

static const RESOURCE *M_Find(const char *const path)
{
    for (int32_t i = 0; i < m_Driver.resources.count; i++) {
        const RESOURCE *const resource = Array_Get(&m_Driver.resources, i);
        if (Str_EqualIgnoreCase(path, resource->path)) {
            return resource;
        }
    }
    return nullptr;
}

static RESULT M_Init(VFS *const files, const bool live_output)
{
    LOAD_CONTEXT context = { .files = files, .prefix = DATA_OPENING_PREFIX };
    Vfs_List(files, context.prefix, M_Visit, &context);
    MUST(context.result);
    context.prefix = DATA_GAME_PREFIX;
    Vfs_List(files, context.prefix, M_Visit, &context);
    MUST(context.result);
    context.prefix = DATA_MUSIC_PREFIX;
    Vfs_List(files, context.prefix, M_Visit, &context);
    MUST(context.result);
    const RESOURCE *const effects = M_Find(DATA_OPENING_PREFIX "/miko.efc");
    FAIL_IF(effects == nullptr, "Missing TH05 resident effect bank");
    const ALLOCATOR *const allocator = Arena_Allocator(&m_Driver.arena);
    MUST(Pmd_Create(
        effects->effects, m_Driver.board, 0, allocator, &m_Driver.pmd));
    if (live_output) {
        MUST(PmdOutput_Open(allocator, &m_Driver.output));
        const AUDIO_GROUP group = AUDIO_GROUP_EFFECTS;
        const uint32_t prime = M_BLOCK_FRAMES * 2;
        MUST(AudioLive_Create(
            &group, 1, AUDIO_LIVE_CAPACITY_FRAMES, prime,
            &m_Driver.beep_output));
    }
    return OK;
}

static const char *M_ProgramPrefix(void)
{
    const bool main = m_Driver.program == PROGRAM_MAIN;
    return main ? DATA_GAME_PREFIX : DATA_OPENING_PREFIX;
}

static void M_Path(
    char path[18], const char *const prefix, const char *const base,
    const char *const extension)
{
    ASSERT(m_Driver.process);
    ASSERT(base[0] != 0 && strlen(base) <= 8);
    snprintf(path, 18, "%s/%s.%s", prefix, base, extension);
}

static RESULT M_LoadEffects(void)
{
    if (m_Audio.effects == EFFECTS_OFF) {
        return OK;
    }
    char path[18];
    const char *const extension =
        m_Audio.effects == EFFECTS_BEEP ? "efs" : "efc";
    M_Path(path, M_ProgramPrefix(), "miko", extension);
    const RESOURCE *const resource = M_Find(path);
    FAIL_IF(resource == nullptr, "Missing TH05 effects %s", path);
    if (m_Audio.effects == EFFECTS_FM) {
        return Pmd_LoadEffects(m_Driver.pmd, resource->effects);
    }
    READER reader;
    Reader_OpenBuffer(&reader, resource->beep, resource->beep_size, path);
    const RESULT result = Beeper_Read(&reader);
    Reader_Close(&reader);
    return result;
}

static RESULT M_Render(const size_t frames)
{
    const RESULT music =
        PmdOutput_Render(m_Driver.output, m_Driver.pmd, frames);
    int16_t mono[M_BLOCK_FRAMES] = {};
    if (m_Driver.process) {
        Beeper_Render(m_Driver.beep_output == nullptr ? nullptr : mono, frames);
    }
    m_Driver.rendered += frames;
    MUST(music);
    if (m_Driver.beep_output != nullptr) {
        float stereo[M_BLOCK_FRAMES * 2];
        for (size_t i = 0; i < frames; i++) {
            stereo[i * 2] = stereo[i * 2 + 1] = (float)mono[i] / 32768.0f;
        }
        const float *const samples[] = { stereo };
        MUST(AudioLive_Submit(m_Driver.beep_output, samples, (uint32_t)frames));
    }
    return OK;
}

// Loads the mod's song in place of the FM song base, and reports whether
// there is one.
static bool M_LoadMidiSong(const char *const base)
{
    if (m_Midi == nullptr) {
        return false;
    }
    Result_Log(MidiOverride_Load(m_Midi, base), LOG_LEVEL_WARNING);
    return MidiSession_GetSong(m_Midi) != nullptr;
}

static void M_LoadSong(const char *const prefix, const char *const base)
{
    if (m_Audio.music == MUSIC_OFF) {
        return;
    }
    Audio_StopSong();
    m_Driver.midi_song = m_Audio.midi && M_LoadMidiSong(base);
    if (m_Driver.midi_song) {
        return;
    }
    char path[18];
    const bool fm26 = m_Audio.music == MUSIC_FM26;
    M_Path(path, prefix, base, fm26 ? "m" : "m2");
    const RESOURCE *resource = M_Find(path);
    if (resource == nullptr && !fm26) {
        M_Path(path, prefix, base, "m");
        resource = M_Find(path);
    }
    if (resource == nullptr) {
        LOG_ERROR("Missing TH05 song %s", path);
        return;
    }
    Pmd_SetSong(m_Driver.pmd, resource->song);
}

RESULT Audio_InitDriver(
    VFS *const files, const PMD_BOARD board, const bool clock8,
    const bool live_output)
{
    ASSERT(m_Driver.arena.base == nullptr);
    FAIL_IF(
        files == nullptr || board < PMD_BOARD_26 || board > PMD_BOARD_YMF288,
        "Invalid TH05 audio driver configuration");
    Arena_Create(&m_Driver.arena, "TH05 audio", 16 * 1024 * 1024);
    Array_Create(&m_Driver.resources, Arena_Allocator(&m_Driver.arena));
    m_Driver.board = board;
    m_Driver.clock8 = clock8;
    const RESULT result = M_Init(files, live_output);
    if (!IS_OK(result)) {
        Audio_ShutdownDriver();
    }
    return result;
}

void Audio_ShutdownDriver(void)
{
    Audio_EndProcess();
    PmdOutput_Close(m_Driver.output);
    AudioLive_Destroy(m_Driver.beep_output);
    Arena_Free(&m_Driver.arena);
    memset(&m_Driver, 0, sizeof(m_Driver));
}

void Audio_InitMidi(const MIDI_SETTINGS *const settings, VFS *const files)
{
    MidiSession_Destroy(m_Midi);
    m_Midi = nullptr;
    m_Driver.midi_song = false;
    if (settings != nullptr && Audio_IsInitialized()) {
        m_Midi = MidiOverride_Create(settings, files, &g_HeapAllocator);
    }
}

RESULT Audio_BeginProcess(
    const PROGRAM_KIND program, const SETTINGS *const settings)
{
    ASSERT(m_Driver.pmd != nullptr && !m_Driver.process);
    FAIL_IF(
        program < PROGRAM_OPENING || program > PROGRAM_ENDING
            || (!m_Driver.started && program != PROGRAM_OPENING),
        "Invalid TH05 audio process");
    MUST(Audio_Configure(settings));
    m_Driver.program = program;
    m_Driver.process = true;
    Beeper_Init(m_Driver.clock8);
    Audio_ResetEffects();
    const RESULT result = M_LoadEffects();
    if (!IS_OK(result)) {
        Audio_EndProcess();
    } else {
        m_Driver.started = true;
    }
    return result;
}

void Audio_EndProcess(void)
{
    if (m_Driver.process) {
        Beeper_Shutdown();
    }
    m_Driver.process = false;
    Audio_ResetEffects();
    memset(&m_Audio, 0, sizeof(m_Audio));
}

RESULT Audio_Configure(const SETTINGS *const settings)
{
    ASSERT(m_Driver.pmd != nullptr);
    FAIL_IF(
        settings == nullptr || settings->music < 0 || settings->music > 3
            || settings->sound_effects < 0 || settings->sound_effects > 2,
        "Invalid TH05 sound modes");
    m_Audio.music = settings->music == 0 //
        ? MUSIC_OFF
        : settings->music == 1 || m_Driver.board == PMD_BOARD_26 //
            ? MUSIC_FM26
            : MUSIC_FM86;
    m_Audio.effects = (EFFECTS_MODE)settings->sound_effects;
    m_Audio.midi = settings->music == 3;
    return OK;
}

RESULT Audio_Advance(const uint64_t elapsed_nanoseconds)
{
    ASSERT(m_Driver.pmd != nullptr);
    FAIL_IF(
        elapsed_nanoseconds < m_Driver.elapsed,
        "TH05 audio time moved backward");
    const uint64_t units =
        elapsed_nanoseconds / M_NANOSECONDS * M_UNITS_PER_SECOND
        + elapsed_nanoseconds % M_NANOSECONDS * M_UNITS_PER_SECOND
            / M_NANOSECONDS;
    const uint64_t target = units / M_SAMPLE_UNITS;
    RESULT result = OK;
    while (m_Driver.rendered < target) {
        const uint64_t remaining = target - m_Driver.rendered;
        const RESULT rendered = M_Render(
            remaining < M_BLOCK_FRAMES ? (size_t)remaining : M_BLOCK_FRAMES);
        if (IS_OK(result)) {
            result = rendered;
        } else {
            Result_Ignore(rendered);
        }
    }
    Pmd_AdvanceTo(m_Driver.pmd, units);
    if (m_Midi != nullptr) {
        MidiSession_Advance(m_Midi, elapsed_nanoseconds);
    }
    m_Driver.elapsed = elapsed_nanoseconds;
    return result;
}

uint64_t Audio_GetNextServiceTime(void)
{
    ASSERT(m_Driver.pmd != nullptr);
    const uint64_t units = Pmd_GetNextTimerTime(m_Driver.pmd);
    const uint64_t seconds = units / M_UNITS_PER_SECOND;
    if (units == UINT64_MAX || seconds > UINT64_MAX / M_NANOSECONDS) {
        return UINT64_MAX;
    }
    const uint64_t base = seconds * M_NANOSECONDS;
    const uint64_t fraction =
        (units % M_UNITS_PER_SECOND * M_NANOSECONDS + M_UNITS_PER_SECOND - 1)
        / M_UNITS_PER_SECOND;
    return fraction > UINT64_MAX - base ? UINT64_MAX : base + fraction;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    for (size_t song = 0; song < MUSIC_COUNT; song++) {
        if (Str_EqualIgnoreCase(name, m_SongNames[song])) {
            *out = (MUSIC_ID)song;
            return OK;
        }
    }
    return FAIL("Unknown TH05 song %s", name);
}

void Audio_LoadSong(const MUSIC_ID song)
{
    ASSERT(song >= 0 && song < MUSIC_COUNT);
    M_LoadSong(M_ProgramPrefix(), m_SongNames[song]);
}

void Audio_LoadMusicRoomSong(const char *const name)
{
    M_LoadSong(DATA_MUSIC_PREFIX, name);
}

void Audio_StartSong(void)
{
    if (m_Driver.midi_song) {
        MidiSession_Play(m_Midi);
    } else if (m_Audio.music != MUSIC_OFF) {
        Pmd_Start(m_Driver.pmd);
    }
}

void Audio_StopSong(void)
{
    if (m_Midi != nullptr) {
        MidiSession_Stop(m_Midi);
    }
    if (m_Audio.music != MUSIC_OFF) {
        Pmd_Stop(m_Driver.pmd);
    }
}

void Audio_FadeSong(const int8_t speed)
{
    if (m_Driver.midi_song) {
        MidiOverride_FadePmd(m_Midi, speed);
    } else if (m_Audio.music != MUSIC_OFF) {
        Pmd_Fade(m_Driver.pmd, speed);
    }
}

bool Audio_IsMusicOn(void)
{
    return m_Audio.music != MUSIC_OFF;
}

bool Audio_AreEffectsOn(void)
{
    return m_Audio.effects != EFFECTS_OFF;
}

void Audio_GetPartNotes(uint8_t out[AUDIO_NOTE_PARTS])
{
    static const uint8_t parts[AUDIO_NOTE_PARTS] = { 0, 1, 2, 3, 4, 6, 7 };
    for (size_t i = 0; i < AUDIO_NOTE_PARTS; i++) {
        out[i] = 0xff;
        if (m_Audio.music == MUSIC_OFF) {
            continue;
        }
        const PMD_PART_NOTE note = Pmd_GetPartNote(m_Driver.pmd, parts[i]);
        const uint8_t gate = MIN(note.gate, 4);
        if (note.remaining > gate && note.remaining > 1) {
            out[i] = note.note;
        }
    }
}

uint16_t Audio_GetSongMeasure(void)
{
    ASSERT(m_Audio.music != MUSIC_OFF);
    if (m_Driver.midi_song) {
        return MidiOverride_GetMeasure(m_Midi);
    }
    return Pmd_GetMeasure(m_Driver.pmd);
}

void Audio_ResetEffects(void)
{
    m_Driver.playing = 255;
    m_Driver.frame = 0;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    if (m_Audio.effects == EFFECTS_OFF || id == AUDIO_EFFECT_NONE) {
        return;
    }
    ASSERT(id >= 0 && (uint16_t)id < ARRAY_SIZE(m_Priorities));
    if (m_Driver.playing == 255) {
        m_Driver.playing = (uint8_t)id;
    } else if (m_Priorities[m_Driver.playing] <= m_Priorities[id]) {
        m_Driver.playing = (uint8_t)id;
        m_Driver.frame = 0;
    }
}

void Audio_UpdateEffects(void)
{
    if (m_Audio.effects == EFFECTS_OFF || m_Driver.playing == 255) {
        return;
    }
    if (m_Driver.frame == 0) {
        if (m_Audio.effects == EFFECTS_BEEP) {
            Result_Ignore(Beeper_Play(m_Driver.playing));
        } else {
            const RESULT result =
                Pmd_PlayEffect(m_Driver.pmd, m_Driver.playing);
            if (!IS_OK(result)) {
                LOG_FATAL("PMD: %s", result.message);
            }
        }
    }
    m_Driver.frame++;
    if (m_Durations[m_Driver.playing] < m_Driver.frame) {
        Audio_ResetEffects();
    }
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
    Audio_ResetEffects();
    Audio_PlayEffect(id);
    Audio_UpdateEffects();
}
