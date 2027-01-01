#include "th09/sound.h"

#include "th09/game_time.h"
#include "th09/settings.h"

#include "core/audio.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/math.h"
#include "core/vfs.h"
#include "midi/session.h"
#include "stg/midi_music.h"
#include "stg/wave.h"

#include <stdlib.h>
#include <string.h>

#define M_SLOT_COUNT 0x80

static SOUND_EVENTS m_SoundEvents = {
    .queue = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
};

const SOUND_EVENTS *const g_SoundEvents = &m_SoundEvents;

#define M_BGM_PATH "thbgm.dat"
#define M_BGM_LIST_PATH "bgm/thbgm.fmt"

#define M_ENTRY_SIZE 0x34
#define M_FORMAT_PCM 1
#define M_BITS_PER_SAMPLE 16

#define M_FILE_COUNT 39
#define M_FADE_DEPTH 5000
#define M_FADE_SHALLOW_DEPTH 1000
#define M_FADE_FRAMES_PER_SECOND 60.0f
#define M_VOLUME_MIN (-10000)
#define M_VOLUME_FLOOR (-5000)
#define M_PLAYFIELD_HALF 144.0f
#define M_PAN_EDGE 1000.0f

typedef struct {
    int32_t file;
    int16_t volume;
} M_SOUND;

typedef struct {
    bool enabled;
    bool effects_loaded;
    AUDIO_SAMPLE *samples[M_FILE_COUNT];
    AUDIO_PLAYBACK *playbacks[SOUND_EFFECT_COUNT];
    SOUND_BGM_LIST tracks;
    AUDIO_STREAM *music;
    // Plays SETTINGS_MUSIC_MIDI, from Sound_InitMidi on.
    MIDI_SESSION *midi;
    // Counts the ticks since the MIDI session was created.
    uint64_t midi_ticks;
    bool music_starting;
    int32_t music_volume;
    int32_t bgm_volume;
    SOUND_FADE_CHANGE fading;
    int32_t fade_frames;
    int32_t fade_total;
} M_PLAYER;

static const char *const m_Files[M_FILE_COUNT] = {
    "se_plst00.wav",   "se_enep00.wav",     "se_pldead00.wav",
    "se_power0.wav",   "se_power1.wav",     "se_tan00.wav",
    "se_tan01.wav",    "se_tan02.wav",      "se_ok00.wav",
    "se_cancel00.wav", "se_select00.wav",   "se_gun00.wav",
    "se_cat00.wav",    "se_lazer00.wav",    "se_lazer01.wav",
    "se_enep01.wav",   "se_damage00.wav",   "se_kira00.wav",
    "se_kira01.wav",   "se_kira02.wav",     "se_extend.wav",
    "se_graze.wav",    "se_pause.wav",      "se_cardget.wav",
    "se_damage01.wav", "se_timeout2.wav",   "se_invalid.wav",
    "se_slash.wav",    "se_charge00.wav",   "se_charge01b.wav",
    "se_exattack.wav", "se_eterase.wav",    "se_gosp.wav",
    "se_life1.wav",    "se_playerdead.wav", "se_chargeup.wav",
    "se_warning.wav",  "se_timestop0.wav",  "se_powerup.wav",
};

static const M_SOUND m_Sounds[SOUND_EFFECT_COUNT] = {
    { 0, -2100 },  { 0, -2400 },  { 1, -1600 },  { 1, -1900 },  { 2, -1500 },
    { 3, -1100 },  { 4, -1100 },  { 5, -1900 },  { 6, -2200 },  { 7, -2400 },
    { 8, -1500 },  { 9, -1500 },  { 10, -1800 }, { 11, -1800 }, { 12, -1100 },
    { 5, -1100 },  { 13, -1300 }, { 14, -1400 }, { 15, -1300 }, { 0, -1900 },
    { 16, -1080 }, { 0, -1900 },  { 5, -900 },   { 6, -1800 },  { 7, -1800 },
    { 17, -1100 }, { 18, -1300 }, { 19, -1500 }, { 20, -500 },  { 0, -1900 },
    { 21, -1100 }, { 38, -300 },  { 21, -1200 }, { 17, -500 },  { 22, -800 },
    { 23, -800 },  { 0, -1900 },  { 24, -1100 }, { 25, -300 },  { 26, -200 },
    { 27, 0 },     { 27, -600 },  { 8, -400 },   { 28, -1000 }, { 29, -1000 },
    { 30, -400 },  { 31, -700 },  { 32, -700 },  { 33, -350 },  { 34, -500 },
    { 35, -900 },  { 36, -900 },  { 37, -900 },  { 12, -500 },
};

static const SOUND_PIECE m_Pieces[SOUND_PIECE_COUNT] = {
    { 0, "th09_00.mid", -1, 0 },   { 2, "th09_01.mid", 0, 1 },
    { 3, "th09_00b.mid", 1, 2 },   { 4, "th09_02.mid", 2, 3 },
    { 5, "th07_10_b.mid", 3, 4 },  { 6, "th08_12.mid", 4, 5 },
    { 7, "th09_05.mid", 5, 6 },    { 8, "th07_09.mid", 6, 7 },
    { 9, "th09_07.mid", 7, 8 },    { 10, "th09_10.mid", 8, 9 },
    { 11, "th09_13.mid", 9, 12 },  { 12, "th09_08_2.mid", 10, 10 },
    { 13, "th09_12.mid", 11, 11 }, { 14, "th09_09.mid", 12, 13 },
    { 15, "th09_11.mid", 13, 14 }, { 1, "th09_00c.mid", -1, 15 },
    { 18, "th09_15.mid", -1, 16 }, { 16, "th09_14.mid", -1, 17 },
    { 17, "th09_17.mid", -1, 18 },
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
    const SOUND_BGM_TRACK *const track, READER *const file,
    AUDIO_STREAM **const out)
{
    *out = nullptr;
    const char *const name = track->name;
    FAIL_IF(
        track->format_tag != M_FORMAT_PCM
            || track->bits_per_sample != M_BITS_PER_SAMPLE
            || track->channels == 0
            || track->block_align != track->channels * 2,
        "track %s of %s is not 16-bit PCM", name, M_BGM_PATH);
    const int32_t block = track->block_align;
    const int32_t start = track->loop_start > 0 ? track->loop_start : 0;
    FAIL_IF(
        track->loop_end < 0 || track->loop_end % block != 0
            || start % block != 0
            || (track->loop_end != 0 && start >= track->loop_end),
        "track %s of %s has a loop that is not whole sample frames", name,
        M_BGM_PATH);
    MUST(Reader_Narrow(file, track->offset, (size_t)track->loop_end));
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

static void M_FreeMusic(void)
{
    if (m_Player.music != nullptr) {
        AudioStream_Free(m_Player.music);
        m_Player.music = nullptr;
    }
    m_Player.music_starting = false;
}

static int32_t M_ScaleVolume(
    const int32_t volume, const int32_t percent, const int32_t power)
{
    if (percent == 0) {
        return M_VOLUME_MIN;
    }
    const float rest = 1.0f - (float)percent / 100.0f;
    float loss = rest;
    for (int32_t i = 1; i < power; i++) {
        loss *= rest;
    }
    const float scaled = (float)(volume - M_VOLUME_FLOOR) * (1.0f - loss);
    return X87_Ftol(scaled) + M_VOLUME_FLOOR;
}

static float M_ConvertPan(const int32_t pan)
{
    const int32_t loss = MIN(abs(pan), -M_VOLUME_MIN);
    const float side = 1.0f - Wave_GetGain(-loss);
    return pan < 0 ? -side : side;
}

static void M_ApplyMusicVolume(void)
{
    m_Player.bgm_volume = g_Settings->bgm_volume;
    if (m_Player.music == nullptr) {
        return;
    }
    const int32_t volume =
        M_ScaleVolume(m_Player.music_volume, m_Player.bgm_volume, 2);
    Result_Log(
        AudioStream_SetVolume(m_Player.music, Wave_GetGain(volume)),
        LOG_LEVEL_WARNING);
}

static void M_SetVolume(const int32_t hundredths_of_db)
{
    m_Player.music_volume = hundredths_of_db;
    M_ApplyMusicVolume();
}

// Plays path's .mid song, and reports whether the synth is open.
static bool M_PlayMidi(const char *const path)
{
    return Result_Ignore(MidiMusic_Play(m_Player.midi, path));
}

static void M_StopMusic(void)
{
    if (m_Player.music != nullptr) {
        AudioStream_Stop(m_Player.music);
    }
    if (m_Player.midi != nullptr) {
        MidiSession_Stop(m_Player.midi);
    }
    m_Player.music_starting = false;
    m_Player.fading = SOUND_FADE_KEEP;
}

static RESULT M_OpenMusic(const char *const path)
{
    const int32_t track = Sound_FindBgmTrack(&m_Player.tracks, path);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), M_BGM_PATH, VFS_STREAM, &reader));
    const RESULT result = M_LoadBgmTrack(
        &m_Player.tracks.tracks[track], &reader, &m_Player.music);
    Reader_Close(&reader);
    return result;
}

// Plays the .mid file in MIDI mode, as App::PlayBgm at 0x0042fcf0 does, or
// the wave track when the synth fails to open. A missing .mid file plays
// silence, as in the original.
static void M_PlayMusic(const char *const path)
{
    M_StopMusic();
    M_FreeMusic();
    if (g_Settings->music == SETTINGS_MUSIC_MIDI && m_Player.midi != nullptr
        && M_PlayMidi(path)) {
        return;
    }
    if (m_Player.tracks.count == 0) {
        return;
    }
    m_Player.music_starting = Result_Log(M_OpenMusic(path), LOG_LEVEL_WARNING);
    M_SetVolume(0);
}

static void M_StartMusic(void)
{
    if (!m_Player.music_starting || m_Player.music == nullptr) {
        return;
    }
    switch (AudioStream_GetState(m_Player.music)) {
    case AUDIO_LOADING:
        break;
    case AUDIO_READY:
        m_Player.music_starting = false;
        Result_Log(AudioStream_Play(m_Player.music), LOG_LEVEL_WARNING);
        break;
    case AUDIO_FAILED:
        Result_Log(AudioStream_GetResult(m_Player.music), LOG_LEVEL_WARNING);
        M_FreeMusic();
        break;
    }
}

static void M_StepFade(void)
{
    const SOUND_FADE_CHANGE fade = m_Player.fading;
    if (fade == SOUND_FADE_KEEP) {
        return;
    }
    m_Player.fade_frames--;
    if (m_Player.fade_frames <= 0) {
        m_Player.fading = SOUND_FADE_KEEP;
        if (fade == SOUND_FADE_OUT) {
            M_StopMusic();
        }
        return;
    }
    const int32_t frames = m_Player.fade_frames;
    const int32_t total = m_Player.fade_total;
    switch (fade) {
    case SOUND_FADE_KEEP:
        break;
    case SOUND_FADE_OUT:
        M_SetVolume(frames * M_FADE_DEPTH / total - M_FADE_DEPTH);
        break;
    case SOUND_FADE_IN:
        M_SetVolume(-(frames * M_FADE_DEPTH / total));
        break;
    case SOUND_FADE_DOWN:
        M_SetVolume(
            frames * M_FADE_SHALLOW_DEPTH / total - M_FADE_SHALLOW_DEPTH);
        break;
    case SOUND_FADE_UP:
        M_SetVolume(-(frames * M_FADE_SHALLOW_DEPTH / total));
        break;
    }
}

// Fades MIDI music only out, as App::FadeOutMusic at 0x0042fe20 does.
static void M_StartFade(const SOUND_FADE_CHANGE fade, const float seconds)
{
    if (fade == SOUND_FADE_OUT && m_Player.midi != nullptr) {
        MidiSession_FadeOut(m_Player.midi, seconds);
    }
    if (m_Player.music == nullptr) {
        return;
    }
    m_Player.fading = fade;
    m_Player.fade_frames = X87_Ftol(seconds * M_FADE_FRAMES_PER_SECOND);
    m_Player.fade_total = m_Player.fade_frames;
    if (fade == SOUND_FADE_IN) {
        M_SetVolume(M_VOLUME_MIN);
    } else if (fade == SOUND_FADE_UP) {
        M_SetVolume(-M_FADE_SHALLOW_DEPTH);
    }
}

static void M_Pause(void)
{
    if (m_Player.music_starting) {
        m_Player.music_starting = false;
    } else if (m_Player.music != nullptr) {
        AudioStream_SetPaused(m_Player.music, true);
    }
}

static void M_Resume(void)
{
    m_Player.music_starting = m_Player.music != nullptr;
}

static void M_ApplyMusic(void)
{
    switch (m_SoundEvents.music) {
    case SOUND_MUSIC_KEEP:
        break;
    case SOUND_MUSIC_PLAY:
        M_PlayMusic(m_SoundEvents.music_path);
        break;
    case SOUND_MUSIC_STOP:
        M_StopMusic();
        break;
    }
    if (m_SoundEvents.fade != SOUND_FADE_KEEP) {
        M_StartFade(m_SoundEvents.fade, m_SoundEvents.fade_seconds);
    }
    switch (m_SoundEvents.pause) {
    case SOUND_PAUSE_KEEP:
        break;
    case SOUND_PAUSE_MUSIC:
        M_Pause();
        break;
    case SOUND_RESUME_MUSIC:
        M_Resume();
        break;
    }
}

static void M_PlayEffectNow(const int32_t sound, const int32_t pan)
{
    const int32_t volume =
        M_ScaleVolume(m_Sounds[sound].volume, g_Settings->se_volume, 3);
    const AUDIO_PLAY_OPTIONS options = {
        .group = AUDIO_GROUP_EFFECTS,
        .volume = Wave_GetGain(volume),
        .pan = M_ConvertPan(pan),
        .pitch = 1.0f,
    };
    AUDIO_PLAYBACK **const playback = &m_Player.playbacks[sound];
    if (*playback == nullptr) {
        Result_Ignore(AudioPlayback_Start(
            m_Player.samples[m_Sounds[sound].file], &options, playback));
        return;
    }
    Result_Ignore(AudioPlayback_SetVolume(*playback, options.volume));
    Result_Ignore(AudioPlayback_SetPan(*playback, options.pan));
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
        const int32_t pan = m_SoundEvents.pan_sums[i] / count;
        m_SoundEvents.queue[i] = -1;
        m_SoundEvents.pan_sums[i] = 0;
        m_SoundEvents.pan_counts[i] = 0;
        if (m_Player.effects_loaded && sound < SOUND_EFFECT_COUNT) {
            M_PlayEffectNow(sound, pan);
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
            if (m_SoundEvents.pan_counts[i] < SOUND_PAN_LIMIT) {
                m_SoundEvents.pan_sums[i] += pan;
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

static void M_AskFade(const SOUND_FADE_CHANGE fade, const float seconds)
{
    if (m_SoundEvents.music == SOUND_MUSIC_STOP) {
        return;
    }
    m_SoundEvents.fade = fade;
    m_SoundEvents.fade_seconds = seconds;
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
    M_Queue(sound, X87_Ftol(x * (M_PAN_EDGE / M_PLAYFIELD_HALF)));
}

void Sound_PlayEffectPanned(const int32_t sound, const int32_t pan)
{
    M_Queue(sound, pan);
}

void Sound_PlayMusic(const char *const path)
{
    const char *request = path;
    Hook_Call(SOUND_EVENT_MUSIC, &request);
    if (M_WavePath(path, m_SoundEvents.music_path)) {
        m_SoundEvents.music = SOUND_MUSIC_PLAY;
        m_SoundEvents.fade = SOUND_FADE_KEEP;
        m_SoundEvents.pause = SOUND_PAUSE_KEEP;
    }
}

void Sound_StopMusic(void)
{
    const char *request = nullptr;
    Hook_Call(SOUND_EVENT_MUSIC, &request);
    m_SoundEvents.music = SOUND_MUSIC_STOP;
    m_SoundEvents.fade = SOUND_FADE_KEEP;
    m_SoundEvents.pause = SOUND_PAUSE_KEEP;
}

void Sound_PauseMusic(void)
{
    m_SoundEvents.pause = SOUND_PAUSE_MUSIC;
}

void Sound_ResumeMusic(void)
{
    m_SoundEvents.pause = SOUND_RESUME_MUSIC;
}

void Sound_FadeOutMusic(const float seconds)
{
    float duration = seconds;
    if (GameTime_GetSpeed() != 0.0f && GameTime_GetSpeed() <= 1.0f) {
        duration = seconds / GameTime_GetSpeed();
    }
    M_AskFade(SOUND_FADE_OUT, (float)X87_Ftol(duration));
}

void Sound_FadeInMusic(const float seconds)
{
    M_AskFade(SOUND_FADE_IN, seconds);
}

void Sound_FadeDownMusic(const float seconds)
{
    M_AskFade(SOUND_FADE_DOWN, seconds);
}

void Sound_FadeUpMusic(const float seconds)
{
    M_AskFade(SOUND_FADE_UP, seconds);
}

const SOUND_PIECE *Sound_FindPiece(const int32_t id)
{
    for (int32_t i = 0; i < SOUND_PIECE_COUNT; i++) {
        if (m_Pieces[i].id == id) {
            return &m_Pieces[i];
        }
    }
    return nullptr;
}

RESULT Sound_LoadBgmList(
    READER *const reader, const ALLOCATOR *const allocator,
    SOUND_BGM_LIST *const out)
{
    *out = (SOUND_BGM_LIST) { .allocator = allocator };
    const size_t start = Reader_Tell(reader);
    int32_t count = 0;
    while (true) {
        FAIL_IF(
            Reader_Remaining(reader) == 0, "%s has no end entry",
            M_BGM_LIST_PATH);
        // As the original, only the first byte of the end entry is read.
        uint8_t first;
        Reader_Read(reader, &first);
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
    return OK;
}

void Sound_FreeBgmList(SOUND_BGM_LIST *const list)
{
    if (list->tracks != nullptr) {
        Allocator_Free(
            list->allocator, list->tracks,
            (size_t)list->count * sizeof(*list->tracks));
    }
    *list = (SOUND_BGM_LIST) {};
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
    memset(&m_Player, 0, sizeof(m_Player));
    FAIL_IF(!Audio_IsInitialized(), "audio is not initialized");
    m_Player.enabled = true;
    const RESULT effects = M_LoadEffects();
    const RESULT tracks = M_LoadTracks();
    if (!IS_OK(effects)) {
        Result_Ignore(tracks);
        return effects;
    }
    return tracks;
}

void Sound_InitMidi(const MIDI_SETTINGS *const settings)
{
    MidiSession_Destroy(m_Player.midi);
    m_Player.midi = nullptr;
    if (m_Player.enabled) {
        m_Player.midi =
            MidiMusic_Create(settings, Host_GetFiles(), &g_HeapAllocator);
        m_Player.midi_ticks = 0;
    }
}

void Sound_Update(void)
{
    if (m_Player.midi != nullptr) {
        m_Player.midi_ticks++;
        MidiMusic_Advance(m_Player.midi, m_Player.midi_ticks);
    }
    if (!m_Player.enabled) {
        Sound_Reset();
        return;
    }
    M_StepFade();
    if (g_Settings->music != SETTINGS_MUSIC_OFF) {
        M_ApplyMusic();
    }
    m_SoundEvents.music = SOUND_MUSIC_KEEP;
    m_SoundEvents.fade = SOUND_FADE_KEEP;
    m_SoundEvents.pause = SOUND_PAUSE_KEEP;
    if (g_Settings->bgm_volume != m_Player.bgm_volume) {
        M_ApplyMusicVolume();
    }
    M_StartMusic();
    if (g_Settings->sound) {
        M_PlayQueued();
    }
}

void Sound_Shutdown(void)
{
    M_FreeMusic();
    MidiSession_Destroy(m_Player.midi);
    M_FreeEffects();
    Sound_FreeBgmList(&m_Player.tracks);
    memset(&m_Player, 0, sizeof(m_Player));
}
