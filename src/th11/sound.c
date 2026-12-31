#include "th11/sound.h"

#include "th11/game_time.h"
#include "th11/settings.h"

#include "core/audio.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/math.h"
#include "core/vfs.h"
#include "stg/wave.h"

#include <string.h>

#define M_SLOT_COUNT 0x80

#define M_BGM_PATH "thbgm.dat"
#define M_BGM_LIST_PATH "bgm/thbgm.fmt"

#define M_ENTRY_SIZE 0x34
#define M_FORMAT_PCM 1
#define M_BITS_PER_SAMPLE 16

#define M_FILE_COUNT 46
#define M_FADE_DEPTH 5000
#define M_FADE_SHALLOW_DEPTH 1000
#define M_VOLUME_MIN (-10000)
#define M_VOLUME_FLOOR (-5000)

typedef struct {
    int32_t file;
    int16_t volume;
} M_SOUND;

typedef struct {
    bool enabled;
    bool effects_loaded;
    bool preload;
    AUDIO_SAMPLE *samples[M_FILE_COUNT];
    AUDIO_PLAYBACK *playbacks[SOUND_EFFECT_COUNT];
    SOUND_BGM_LIST tracks;
    AUDIO_STREAM *music;
    AUDIO_STREAM *prepared[SOUND_PREPARED_COUNT];
    char prepared_paths[SOUND_PREPARED_COUNT][SOUND_PATH_SIZE];
    AUDIO_STREAM *direct;
    SOUND_COMMAND commands[SOUND_MUSIC_QUEUE_SIZE];
    int32_t command_count;
    bool command_started;
    bool paused;
    bool active;
    SOUND_MUSIC_CHANGE fading;
    int32_t fade_frames;
    int32_t fade_total;
} M_PLAYER;

static SOUND_EVENTS m_SoundEvents = {
    .queue = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
};

const SOUND_EVENTS *const g_SoundEvents = &m_SoundEvents;

static const char *const m_Files[M_FILE_COUNT] = {
    "se_plst00.wav",   "se_enep00.wav",   "se_pldead00.wav", "se_power0.wav",
    "se_power1.wav",   "se_tan00.wav",    "se_tan01.wav",    "se_tan02.wav",
    "se_ok00.wav",     "se_cancel00.wav", "se_select00.wav", "se_gun00.wav",
    "se_cat00.wav",    "se_lazer00.wav",  "se_lazer01.wav",  "se_enep01.wav",
    "se_damage00.wav", "se_item00.wav",   "se_kira00.wav",   "se_kira01.wav",
    "se_kira02.wav",   "se_timeout.wav",  "se_graze.wav",    "se_powerup.wav",
    "se_pause.wav",    "se_cardget.wav",  "se_option.wav",   "se_damage01.wav",
    "se_timeout2.wav", "se_invalid.wav",  "se_slash.wav",    "se_ch00.wav",
    "se_ch01.wav",     "se_hint00.wav",   "se_extend.wav",   "se_cardget.wav",
    "se_water.wav",    "se_warpl.wav",    "se_warpr.wav",    "se_nep00.wav",
    "se_msl.wav",      "se_bonus.wav",    "se_bonus2.wav",   "se_cat01.wav",
    "se_enep02.wav",   "se_alert.wav",
};

static const M_SOUND m_Sounds[SOUND_EFFECT_COUNT] = {
    { 0, -1900 },  { 0, -2100 },  { 1, -1200 },  { 1, -1500 },  { 2, -1100 },
    { 3, -700 },   { 4, -700 },   { 5, -1900 },  { 6, -2200 },  { 7, -2400 },
    { 8, -500 },   { 9, -400 },   { 10, -800 },  { 11, -1500 }, { 12, -1000 },
    { 5, -1100 },  { 13, -1300 }, { 14, -1400 }, { 15, -900 },  { 16, -880 },
    { 17, -1500 }, { 5, -300 },   { 6, -1800 },  { 7, -1800 },  { 18, -1100 },
    { 19, -1300 }, { 20, -1500 }, { 21, -500 },  { 22, -1100 }, { 23, -800 },
    { 22, -1200 }, { 18, -500 },  { 24, -800 },  { 25, -800 },  { 26, -800 },
    { 27, -500 },  { 28, -300 },  { 29, 0 },     { 30, 0 },     { 30, -600 },
    { 8, -300 },   { 31, -300 },  { 32, -300 },  { 33, -300 },  { 34, -100 },
    { 35, 0 },     { 36, -800 },  { 37, -200 },  { 38, -200 },  { 39, -200 },
    { 40, -1100 }, { 41, 0 },     { 42, 0 },     { 43, 0 },     { 44, -500 },
    { 45, -100 },
};

static M_PLAYER m_Player;

static bool M_WavePath(const char *const path, char *const out)
{
    const size_t length = strlen(path);
    const char *const dot = strrchr(path, '.');
    const size_t stem = dot != nullptr ? (size_t)(dot + 1 - path) : 0;
    if (dot == nullptr || length + 3 >= SOUND_PATH_SIZE) {
        return false;
    }
    memcpy(out, path, length + 1);
    memcpy(out + stem, "wav", 3);
    if (length < stem + 3) {
        out[stem + 3] = '\0';
    }
    return true;
}

static void M_ReadTrack(READER *const reader, SOUND_BGM_TRACK *const track)
{
    Reader_ReadBytes(reader, track->name, sizeof(track->name));
    Reader_Read(reader, &track->offset);
    Reader_Read(reader, &track->size);
    Reader_Read(reader, &track->loop_start);
    Reader_Read(reader, &track->loop_end);
    Reader_Read(reader, &track->format_tag);
    Reader_Read(reader, &track->channels);
    Reader_Read(reader, &track->sample_rate);
    Reader_Skip(reader, 4);
    Reader_Read(reader, &track->block_align);
    Reader_Read(reader, &track->bits_per_sample);
    Reader_Skip(reader, 4);
}

static RESULT M_LoadBgmTrack(
    const SOUND_BGM_TRACK *const track, READER *const file, const bool preload,
    AUDIO_STREAM **const out)
{
    *out = nullptr;
    const char *const name = track->name;
    FAIL_IF(
        track->format_tag != M_FORMAT_PCM
            || track->bits_per_sample != M_BITS_PER_SAMPLE
            || track->sample_rate == 0 || track->channels == 0
            || track->block_align != track->channels * 2,
        "track %s of %s is not 16-bit PCM", name, M_BGM_PATH);
    const int32_t block = track->block_align;
    const int32_t start = track->loop_start > 0 ? track->loop_start : 0;
    FAIL_IF(
        track->loop_end <= 0
            || (track->size != 0 && (uint32_t)track->loop_end > track->size)
            || track->loop_end % block != 0 || start % block != 0
            || start >= track->loop_end,
        "track %s of %s has a loop that is not whole sample frames", name,
        M_BGM_PATH);
    // The stored size runs into the next track, and past the end of
    // thbgm.dat for the last one, so only the loop end is read.
    const size_t size = (size_t)track->loop_end;
    FAIL_IF(
        (uint64_t)track->offset + size > Reader_Size(file),
        "track %s ends past the end of %s", name, M_BGM_PATH);
    MUST(Reader_Narrow(file, track->offset, size));
    if (preload) {
        uint8_t *const data = Reader_ReadAlloc(file, size, &g_HeapAllocator);
        MUST(Reader_Result(file));
        Reader_Close(file);
        Reader_OpenOwnedBuffer(file, data, size, &g_HeapAllocator, M_BGM_PATH);
    }
    const AUDIO_PLAY_OPTIONS options = {
        .group = AUDIO_GROUP_MUSIC,
        .volume = 1.0f,
        .pan = 0.0f,
        .pitch = 1.0f,
        .loop = {
            .enabled = track->loop_end != 0,
            .begin = (uint64_t)(start / block),
            .end = (uint64_t)(track->loop_end / block),
        },
    };
    const AUDIO_PCM_FORMAT format = {
        .sample_rate = track->sample_rate,
        .channels = track->channels,
    };
    return AudioStream_LoadPcm(file, format, &options, out);
}

static RESULT M_LoadEffect(const int32_t file)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), m_Files[file], VFS_IN_MEMORY, &reader));
    RESULT result = Wave_Check(&reader, m_Files[file]);
    if (IS_OK(result)) {
        result = AudioSample_Load(&reader, &m_Player.samples[file]);
    }
    Reader_Close(&reader);
    return result;
}

static void M_FreeEffects(void)
{
    for (int32_t i = 0; i < SOUND_EFFECT_COUNT; i++) {
        AudioPlayback_Destroy(m_Player.playbacks[i]);
        m_Player.playbacks[i] = nullptr;
    }
    AudioSample_FreeEach(m_Player.samples, M_FILE_COUNT);
    for (int32_t i = 0; i < M_FILE_COUNT; i++) {
        m_Player.samples[i] = nullptr;
    }
    m_Player.effects_loaded = false;
}

static RESULT M_LoadEffects(void)
{
    for (int32_t i = 0; i < M_FILE_COUNT; i++) {
        const RESULT result = M_LoadEffect(i);
        if (!IS_OK(result)) {
            M_FreeEffects();
            return result;
        }
    }
    m_Player.effects_loaded = true;
    return OK;
}

static RESULT M_LoadTracks(void)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), M_BGM_LIST_PATH, VFS_IN_MEMORY, &reader));
    const RESULT result =
        Sound_LoadBgmList(&reader, &g_HeapAllocator, &m_Player.tracks);
    Reader_Close(&reader);
    return result;
}

static int32_t M_ScaleVolume(
    const int32_t volume, const int32_t percent, const int32_t power)
{
    if (percent == 0) {
        return M_VOLUME_MIN;
    }
    const float level = (float)percent / 100.0f;
    const float rest = 1.0f - level;
    float loss = rest;
    for (int32_t i = 1; i < power; i++) {
        loss = (float)(loss * rest);
    }
    const float gain = 1.0f - loss;
    const float scaled = gain * (float)(int32_t)((uint32_t)volume + 5000u);
    return (int32_t)((uint32_t)X87_Ftol(scaled) - 5000u);
}

static float M_ConvertPan(const int32_t pan)
{
    const int32_t loss = pan < 0 ? -pan : pan;
    const float side = 1.0f - Wave_GetGain(-loss);
    return pan < 0 ? -side : side;
}

static void M_SetVolume(const int32_t base)
{
    const int32_t volume = M_ScaleVolume(base, g_Settings->bgm_volume, 2);
    if (m_Player.music != nullptr && volume >= M_VOLUME_MIN && volume <= 0) {
        Result_Log(
            AudioStream_SetVolume(m_Player.music, Wave_GetGain(volume)),
            LOG_LEVEL_WARNING);
    }
}

static void M_StopMusic(void)
{
    if (m_Player.music != nullptr) {
        AudioStream_Stop(m_Player.music);
    }
    m_Player.active = false;
    m_Player.paused = false;
    m_Player.fading = SOUND_MUSIC_PREPARE;
}

static RESULT M_OpenMusic(
    const char *const path, const bool preload, AUDIO_STREAM **const out)
{
    *out = nullptr;
    FAIL_IF(m_Player.tracks.count == 0, "music track list is unavailable");
    const int32_t track = Sound_FindBgmTrack(&m_Player.tracks, path);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), M_BGM_PATH, VFS_STREAM, &reader));
    const RESULT result =
        M_LoadBgmTrack(&m_Player.tracks.tracks[track], &reader, preload, out);
    Reader_Close(&reader);
    return result;
}

static bool M_Ready(AUDIO_STREAM *const stream)
{
    if (stream == nullptr) {
        return true;
    }
    const AUDIO_LOAD_STATE state = AudioStream_GetState(stream);
    if (state == AUDIO_FAILED) {
        Result_Log(AudioStream_GetResult(stream), LOG_LEVEL_WARNING);
    }
    return state != AUDIO_LOADING;
}

static void M_StepFade(void)
{
    const SOUND_MUSIC_CHANGE fade = m_Player.fading;
    if (fade < SOUND_MUSIC_FADE_OUT || fade > SOUND_MUSIC_FADE_UP) {
        return;
    }
    m_Player.fade_frames = (int32_t)((uint32_t)m_Player.fade_frames - 1u);
    const int32_t frames = m_Player.fade_frames;
    if (frames <= 0) {
        m_Player.fading = SOUND_MUSIC_PREPARE;
        if (fade == SOUND_MUSIC_FADE_OUT && m_Player.music != nullptr) {
            AudioStream_Stop(m_Player.music);
        }
        return;
    }
    int32_t scale = M_FADE_DEPTH;
    int32_t offset = -M_FADE_DEPTH;
    switch (fade) {
    case SOUND_MUSIC_FADE_IN:
        scale = -M_FADE_DEPTH;
        offset = 0;
        break;
    case SOUND_MUSIC_FADE_DOWN:
        scale = M_FADE_SHALLOW_DEPTH;
        offset = -M_FADE_SHALLOW_DEPTH;
        break;
    case SOUND_MUSIC_FADE_UP:
        scale = -M_FADE_SHALLOW_DEPTH;
        offset = 0;
        break;
    default:
        break;
    }
    const int32_t product = (int32_t)((uint32_t)frames * (uint32_t)scale);
    const int32_t volume =
        (int32_t)((uint32_t)(product / m_Player.fade_total) + (uint32_t)offset);
    M_SetVolume(volume);
}

static bool M_ApplyCommand(const SOUND_COMMAND *const command)
{
    const int32_t slot = command->slot;
    switch (command->kind) {
    case SOUND_MUSIC_PREPARE: {
        if (!m_Player.preload) {
            memcpy(
                m_Player.prepared_paths[slot], command->path, SOUND_PATH_SIZE);
            return true;
        }
        AUDIO_STREAM **const stream = &m_Player.prepared[slot];
        if (!m_Player.command_started) {
            M_StopMusic();
            m_Player.music = nullptr;
            AudioStream_Free(m_Player.direct);
            m_Player.direct = nullptr;
            if (strcmp(m_Player.prepared_paths[slot], command->path) != 0
                || *stream == nullptr
                || AudioStream_GetState(*stream) == AUDIO_FAILED) {
                AudioStream_Free(*stream);
                *stream = nullptr;
                memcpy(
                    m_Player.prepared_paths[slot], command->path,
                    SOUND_PATH_SIZE);
                Result_Log(
                    M_OpenMusic(command->path, true, stream),
                    LOG_LEVEL_WARNING);
            }
            m_Player.command_started = true;
        }
        return M_Ready(*stream);
    }
    case SOUND_MUSIC_PLAY:
        if (g_Settings->music == SETTINGS_MUSIC_OFF
            && (slot >= 0 || m_Player.music == nullptr)) {
            return true;
        }
        if (!m_Player.command_started) {
            M_StopMusic();
            if (m_Player.preload && slot >= 0) {
                m_Player.music = m_Player.prepared[slot];
                if (m_Player.music != nullptr
                    && AudioStream_GetState(m_Player.music) == AUDIO_READY) {
                    Result_Log(
                        AudioStream_Seek(m_Player.music, 0), LOG_LEVEL_WARNING);
                }
            } else {
                AudioStream_Free(m_Player.direct);
                m_Player.direct = nullptr;
                const char *const path =
                    slot < 0 ? command->path : m_Player.prepared_paths[slot];
                Result_Log(
                    M_OpenMusic(path, false, &m_Player.direct),
                    LOG_LEVEL_WARNING);
                m_Player.music = m_Player.direct;
            }
            m_Player.command_started = true;
        }
        if (!M_Ready(m_Player.music)) {
            return false;
        }
        if (m_Player.music != nullptr
            && AudioStream_GetState(m_Player.music) == AUDIO_READY) {
            M_SetVolume(0);
            m_Player.active =
                Result_Log(AudioStream_Play(m_Player.music), LOG_LEVEL_WARNING);
        }
        return true;
    case SOUND_MUSIC_STOP:
        M_StopMusic();
        break;
    case SOUND_MUSIC_PAUSE:
        if (g_Settings->music != SETTINGS_MUSIC_WAVE) {
            break;
        }
        m_Player.paused = m_Player.active;
        m_Player.active = false;
        if (m_Player.music != nullptr && m_Player.paused) {
            AudioStream_SetPaused(m_Player.music, true);
        }
        break;
    case SOUND_MUSIC_RESUME:
        if (g_Settings->music != SETTINGS_MUSIC_WAVE) {
            break;
        }
        if (m_Player.music != nullptr && m_Player.paused) {
            m_Player.active =
                Result_Log(AudioStream_Play(m_Player.music), LOG_LEVEL_WARNING);
            m_Player.paused = false;
        }
        break;
    case SOUND_MUSIC_VOLUME:
        M_SetVolume(g_Settings->bgm_volume);
        break;
    default:
        if (m_Player.music != nullptr) {
            m_Player.fading = command->kind;
            m_Player.fade_frames = X87_Ftol(command->fade_seconds * 60.0f);
            m_Player.fade_total = m_Player.fade_frames;
        }
        break;
    }
    return true;
}

static void M_ApplyMusic(void)
{
    int32_t taken = 0;
    while (taken < m_SoundEvents.command_count
           && m_Player.command_count < SOUND_MUSIC_QUEUE_SIZE) {
        m_Player.commands[m_Player.command_count++] =
            m_SoundEvents.commands[taken++];
    }
    m_SoundEvents.command_count = 0;
    while (m_Player.command_count > 0) {
        if (!M_ApplyCommand(&m_Player.commands[0])) {
            break;
        }
        m_Player.command_count--;
        memmove(
            m_Player.commands, m_Player.commands + 1,
            (size_t)m_Player.command_count * sizeof(SOUND_COMMAND));
        m_Player.command_started = false;
    }
}

static void M_PlayEffectNow(const int32_t sound, const int32_t pan)
{
    const int32_t volume =
        M_ScaleVolume(m_Sounds[sound].volume, g_Settings->se_volume, 3);
    const bool volume_valid = volume >= M_VOLUME_MIN && volume <= 0;
    const bool pan_valid = pan >= M_VOLUME_MIN && pan <= -M_VOLUME_MIN;
    const AUDIO_PLAY_OPTIONS options = {
        .group = AUDIO_GROUP_EFFECTS,
        .volume = Wave_GetGain(volume_valid ? volume : m_Sounds[sound].volume),
        .pan = pan_valid ? M_ConvertPan(pan) : 0.0f,
        .pitch = 1.0f,
    };
    AUDIO_PLAYBACK **const playback = &m_Player.playbacks[sound];
    if (*playback == nullptr) {
        Result_Ignore(AudioPlayback_Start(
            m_Player.samples[m_Sounds[sound].file], &options, playback));
        return;
    }
    if (volume_valid) {
        Result_Ignore(AudioPlayback_SetVolume(*playback, options.volume));
    }
    if (pan_valid) {
        Result_Ignore(AudioPlayback_SetPan(*playback, options.pan));
    }
    AudioPlayback_Restart(*playback);
}

static void M_PlayQueued(void)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        const int32_t sound = m_SoundEvents.queue[i];
        if (sound < 0) {
            break;
        }
        const int32_t count = m_SoundEvents.pan_counts[i];
        const int32_t pan = count > 0 ? m_SoundEvents.pan_sums[i] / count : 0;
        m_SoundEvents.queue[i] = -1;
        m_SoundEvents.pan_sums[i] = 0;
        m_SoundEvents.pan_counts[i] = 0;
        if (m_Player.effects_loaded && sound < SOUND_EFFECT_COUNT) {
            if (count < 0) {
                if (m_Player.playbacks[sound] != nullptr) {
                    AudioPlayback_Stop(m_Player.playbacks[sound]);
                }
            } else {
                M_PlayEffectNow(sound, pan);
            }
        }
    }
}

static void M_Queue(const int32_t sound, const int32_t pan)
{
    if (sound < 0 || sound >= M_SLOT_COUNT) {
        return;
    }
    int32_t i = 0;
    while (i < SOUND_QUEUE_SIZE && m_SoundEvents.queue[i] >= 0) {
        if (m_SoundEvents.queue[i] == sound) {
            if (m_SoundEvents.pan_counts[i] >= 0
                && m_SoundEvents.pan_counts[i] < SOUND_PAN_LIMIT) {
                m_SoundEvents.pan_sums[i] =
                    (int32_t)((uint32_t)m_SoundEvents.pan_sums[i]
                              + (uint32_t)pan);
                m_SoundEvents.pan_counts[i]++;
            }
            return;
        }
        i++;
    }
    if (i < SOUND_QUEUE_SIZE) {
        m_SoundEvents.queue[i] = sound;
        m_SoundEvents.pan_sums[i] = pan;
        m_SoundEvents.pan_counts[i] = 1;
    }
}

static SOUND_COMMAND *M_Command(const SOUND_MUSIC_CHANGE kind)
{
    if (m_SoundEvents.command_count == SOUND_MUSIC_QUEUE_SIZE) {
        return nullptr;
    }
    SOUND_COMMAND *const command =
        &m_SoundEvents.commands[m_SoundEvents.command_count++];
    memset(command, 0, sizeof(*command));
    command->kind = kind;
    command->slot = -1;
    return command;
}

static void M_AskFade(const SOUND_MUSIC_CHANGE kind, const float seconds)
{
    SOUND_COMMAND *const command = M_Command(kind);
    if (command != nullptr) {
        command->fade_seconds = seconds;
    }
}

static void M_AskPath(
    const SOUND_MUSIC_CHANGE kind, const int32_t slot, const char *const path)
{
    char wave[SOUND_PATH_SIZE] = {};
    if (path == nullptr || !M_WavePath(path, wave)) {
        return;
    }
    SOUND_COMMAND *const command = M_Command(kind);
    if (command != nullptr) {
        command->slot = slot;
        memcpy(command->path, wave, sizeof(wave));
    }
}

void Sound_Reset(void)
{
    memset(&m_SoundEvents, 0, sizeof(m_SoundEvents));
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        m_SoundEvents.queue[i] = -1;
    }
}

void Sound_PlayEffect(const int32_t sound)
{
    M_Queue(sound, 0);
}

void Sound_PlayEffectAt(const int32_t sound, const float x)
{
    const float scaled = x * 1000.0f;
    M_Queue(sound, X87_Ftol(scaled / 192.0f));
}

void Sound_StopEffect(const int32_t sound)
{
    M_Queue(sound, 0);
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        if (m_SoundEvents.queue[i] == sound && sound >= 0
            && sound < M_SLOT_COUNT) {
            m_SoundEvents.pan_counts[i] = -1;
            m_SoundEvents.pan_sums[i] = 0;
            break;
        }
    }
}

void Sound_PrepareMusic(const int32_t slot, const char *const path)
{
    if (slot >= 0 && slot < SOUND_PREPARED_COUNT) {
        M_AskPath(SOUND_MUSIC_PREPARE, slot, path);
    }
}

void Sound_PlayPreparedMusic(const int32_t slot)
{
    if (slot < 0 || slot >= SOUND_PREPARED_COUNT) {
        return;
    }
    SOUND_COMMAND *const command = M_Command(SOUND_MUSIC_PLAY);
    if (command != nullptr) {
        command->slot = slot;
    }
}

void Sound_PlayMusic(const char *const path)
{
    M_AskPath(SOUND_MUSIC_PLAY, -1, path);
}

void Sound_StopMusic(void)
{
    M_Command(SOUND_MUSIC_STOP);
}

void Sound_PauseMusic(void)
{
    M_Command(SOUND_MUSIC_PAUSE);
}

void Sound_ResumeMusic(void)
{
    M_Command(SOUND_MUSIC_RESUME);
}

void Sound_FadeOutMusic(const float seconds)
{
    const float speed = GameTime_GetSpeed();
    const float adjusted =
        speed == 0.0f || speed > 1.0f ? seconds : seconds / speed;
    M_AskFade(SOUND_MUSIC_FADE_OUT, (float)X87_Ftol(adjusted));
}

void Sound_FadeInMusic(const float seconds)
{
    M_AskFade(SOUND_MUSIC_FADE_IN, seconds);
}

void Sound_FadeDownMusic(const float seconds)
{
    M_AskFade(SOUND_MUSIC_FADE_DOWN, seconds);
}

void Sound_FadeUpMusic(const float seconds)
{
    M_AskFade(SOUND_MUSIC_FADE_UP, seconds);
}

void Sound_RefreshMusicVolume(void)
{
    M_Command(SOUND_MUSIC_VOLUME);
}

RESULT Sound_LoadBgmList(
    READER *const reader, const ALLOCATOR *const allocator,
    SOUND_BGM_LIST *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = allocator;
    MUST(Reader_Result(reader));
    const size_t start = Reader_Tell(reader);
    int32_t count = 0;
    while (true) {
        FAIL_IF(
            Reader_Remaining(reader) == 0, "%s has no end entry",
            M_BGM_LIST_PATH);
        // Accept a one-byte zero end entry.
        uint8_t first;
        Reader_Read(reader, &first);
        MUST(Reader_Result(reader));
        if (first == 0) {
            break;
        }
        Reader_Seek(reader, start + (size_t)count * M_ENTRY_SIZE);
        SOUND_BGM_TRACK track;
        M_ReadTrack(reader, &track);
        MUST(Reader_Result(reader), "%s", M_BGM_LIST_PATH);
        FAIL_IF(
            memchr(track.name, '\0', sizeof(track.name)) == nullptr,
            "%s: the name of track %d has no end", M_BGM_LIST_PATH, count);
        count++;
    }
    FAIL_IF(count == 0, "%s has no track", M_BGM_LIST_PATH);
    out->tracks =
        Allocator_Alloc(allocator, (size_t)count * sizeof(*out->tracks));
    out->count = count;
    Reader_Seek(reader, start);
    for (int32_t i = 0; i < count; i++) {
        M_ReadTrack(reader, &out->tracks[i]);
    }
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Sound_FreeBgmList(out);
    }
    return result;
}

void Sound_FreeBgmList(SOUND_BGM_LIST *const list)
{
    if (list->tracks != nullptr) {
        Allocator_Free(
            list->allocator, list->tracks,
            (size_t)list->count * sizeof(*list->tracks));
    }
    memset(list, 0, sizeof(*list));
}

int32_t Sound_FindBgmTrack(
    const SOUND_BGM_LIST *const list, const char *const path)
{
    const char *name = strrchr(path, '/');
    if (name == nullptr) {
        name = strrchr(path, '\\');
    }
    name = name != nullptr ? name + 1 : path;
    for (int32_t i = 0; i < list->count; i++) {
        if (strcmp(list->tracks[i].name, name) == 0) {
            return i;
        }
    }
    return 0;
}

RESULT Sound_Init(void)
{
    Sound_Shutdown();
    FAIL_IF(!Audio_IsInitialized(), "audio is not initialized");
    m_Player.enabled = true;
    m_Player.preload = g_Settings->preload_music;
    const RESULT effects = M_LoadEffects();
    const RESULT tracks = M_LoadTracks();
    if (!IS_OK(effects)) {
        Result_Ignore(tracks);
        return effects;
    }
    return tracks;
}

void Sound_Update(void)
{
    if (!m_Player.enabled) {
        Sound_Reset();
        return;
    }
    M_ApplyMusic();
    if (g_Settings->sound) {
        M_PlayQueued();
    }
    M_StepFade();
}

void Sound_Shutdown(void)
{
    m_Player.music = nullptr;
    AudioStream_Free(m_Player.direct);
    for (int32_t i = 0; i < SOUND_PREPARED_COUNT; i++) {
        AudioStream_Free(m_Player.prepared[i]);
    }
    M_FreeEffects();
    Sound_FreeBgmList(&m_Player.tracks);
    memset(&m_Player, 0, sizeof(m_Player));
}
