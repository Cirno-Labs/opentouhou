#include "th07/sound.h"

#include "th07/game_time.h"
#include "th07/settings.h"

#include "core/audio.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/math.h"
#include "core/vfs.h"
#include "midi/session.h"
#include "stg/midi_music.h"
#include "stg/wave.h"

#include <string.h>

#define M_SLOT_COUNT 0x80

static SOUND_EVENTS m_SoundEvents = { .queue = { -1, -1, -1, -1, -1 } };
const SOUND_EVENTS *const g_SoundEvents = &m_SoundEvents;

#define M_BGM_PATH "thbgm.dat"
#define M_BGM_LIST_PATH "bgm/thbgm.fmt"
#define M_MIDI_INIT_PATH "bgm/init.mid"

#define M_ENTRY_SIZE 0x34
#define M_FORMAT_PCM 1
#define M_BITS_PER_SAMPLE 16

#define M_FILE_COUNT 30
#define M_FADE_DEPTH 5000
#define M_FADE_FRAMES_PER_SECOND 60.0f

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
    bool fading;
    int32_t fade_frames;
    int32_t fade_total;
} M_PLAYER;

static const char *const m_Files[M_FILE_COUNT] = {
    "data/wav/se_plst00.wav",   "data/wav/se_enep00.wav",
    "data/wav/se_pldead00.wav", "data/wav/se_power0.wav",
    "data/wav/se_power1.wav",   "data/wav/se_tan00.wav",
    "data/wav/se_tan01.wav",    "data/wav/se_tan02.wav",
    "data/wav/se_ok00.wav",     "data/wav/se_cancel00.wav",
    "data/wav/se_select00.wav", "data/wav/se_gun00.wav",
    "data/wav/se_cat00.wav",    "data/wav/se_lazer00.wav",
    "data/wav/se_lazer01.wav",  "data/wav/se_enep01.wav",
    "data/wav/se_nep00.wav",    "data/wav/se_damage00.wav",
    "data/wav/se_item00.wav",   "data/wav/se_kira00.wav",
    "data/wav/se_kira01.wav",   "data/wav/se_kira02.wav",
    "data/wav/se_extend.wav",   "data/wav/se_timeout.wav",
    "data/wav/se_graze.wav",    "data/wav/se_powerup.wav",
    "data/wav/se_border.wav",   "data/wav/se_bonus.wav",
    "data/wav/se_bonus2.wav",   "data/wav/se_pause.wav",
};

static const M_SOUND m_Sounds[SOUND_EFFECT_COUNT] = {
    { 0, -2000 },  { 0, -2500 },  { 1, -1200 },  { 1, -1500 },  { 2, -1000 },
    { 3, -400 },   { 4, -400 },   { 5, -1500 },  { 6, -1700 },  { 7, -1900 },
    { 8, -1000 },  { 9, -1000 },  { 10, -1700 }, { 11, -1200 }, { 12, -900 },
    { 5, -1500 },  { 13, -900 },  { 14, -900 },  { 15, -900 },  { 16, -200 },
    { 17, -1400 }, { 18, -1300 }, { 5, -100 },   { 6, -1800 },  { 7, -1800 },
    { 19, -800 },  { 20, -1000 }, { 21, -1300 }, { 22, -300 },  { 23, -900 },
    { 24, -900 },  { 25, -500 },  { 26, -300 },  { 27, -300 },  { 24, -300 },
    { 19, 0 },     { 28, -300 },  { 29, -300 },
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
    m_Player.fading = false;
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

// Plays the .mid file in MIDI mode, as App::PlayMusic at 0x00439f4d does,
// or the wave track when the synth fails to open.
static void M_PlayMusic(const char *const path)
{
    M_StopMusic();
    M_FreeMusic();
    if (g_Settings->music == SETTINGS_MUSIC_MIDI && m_Player.midi != nullptr
        && M_PlayMidi(path)) {
        return;
    }
    if (m_Player.tracks.count != 0) {
        m_Player.music_starting =
            Result_Log(M_OpenMusic(path), LOG_LEVEL_WARNING);
    }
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

static void M_SetVolume(const int32_t hundredths_of_db)
{
    if (m_Player.music != nullptr) {
        Result_Log(
            AudioStream_SetVolume(
                m_Player.music, Wave_GetGain(hundredths_of_db)),
            LOG_LEVEL_WARNING);
    }
}

static void M_StepFade(void)
{
    if (!m_Player.fading) {
        return;
    }
    m_Player.fade_frames--;
    if (m_Player.fade_frames <= 0) {
        m_Player.fading = false;
        m_Player.music_starting = false;
        if (m_Player.music != nullptr) {
            AudioStream_Stop(m_Player.music);
        }
        return;
    }
    M_SetVolume(
        m_Player.fade_frames * M_FADE_DEPTH / m_Player.fade_total
        - M_FADE_DEPTH);
}

static void M_FadeOut(const int32_t seconds)
{
    if (m_Player.midi != nullptr) {
        MidiSession_FadeOut(m_Player.midi, (float)seconds);
    }
    if (m_Player.music == nullptr) {
        return;
    }
    m_Player.fading = true;
    m_Player.fade_frames = X87_Ftol((float)seconds * M_FADE_FRAMES_PER_SECOND);
    m_Player.fade_total = m_Player.fade_frames;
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
    // GameManager::DeletedCallback at 0x0042f2e4 plays init.mid after it
    // stops the music, in MIDI mode only.
    if (m_SoundEvents.midi_init && g_Settings->music == SETTINGS_MUSIC_MIDI
        && m_Player.midi != nullptr) {
        M_PlayMidi(M_MIDI_INIT_PATH);
    }
    if (m_SoundEvents.fade_out) {
        M_FadeOut(m_SoundEvents.fade_seconds);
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

static void M_PlayQueued(void)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        const int32_t sound = m_SoundEvents.queue[i];
        if (sound < 0) {
            break;
        }
        m_SoundEvents.queue[i] = -1;
        if (!m_Player.effects_loaded || sound >= SOUND_EFFECT_COUNT) {
            continue;
        }
        AUDIO_PLAYBACK **const playback = &m_Player.playbacks[sound];
        if (*playback != nullptr) {
            AudioPlayback_Restart(*playback);
            continue;
        }
        const AUDIO_PLAY_OPTIONS options = {
            .group = AUDIO_GROUP_EFFECTS,
            .volume = Wave_GetGain(m_Sounds[sound].volume),
            .pan = 0.0f,
            .pitch = 1.0f,
        };
        Result_Ignore(AudioPlayback_Start(
            m_Player.samples[m_Sounds[sound].file], &options, playback));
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
    if (sound < 0 || sound >= M_SLOT_COUNT) {
        return;
    }
    int32_t i = 0;
    while (i < SOUND_QUEUE_SIZE && m_SoundEvents.queue[i] >= 0) {
        if (m_SoundEvents.queue[i] == sound) {
            return;
        }
        i++;
    }
    if (i < SOUND_QUEUE_SIZE) {
        m_SoundEvents.queue[i] = sound;
    }
}

void Sound_PlayMusic(const char *const path)
{
    if (M_WavePath(path, m_SoundEvents.music_path)) {
        m_SoundEvents.music = SOUND_MUSIC_PLAY;
        m_SoundEvents.midi_init = false;
        m_SoundEvents.fade_out = false;
        m_SoundEvents.pause = SOUND_PAUSE_KEEP;
    }
}

void Sound_StopMusic(void)
{
    m_SoundEvents.music = SOUND_MUSIC_STOP;
    m_SoundEvents.music_stops++;
    m_SoundEvents.fade_out = false;
    m_SoundEvents.pause = SOUND_PAUSE_KEEP;
}

void Sound_PlayMidiInit(void)
{
    m_SoundEvents.midi_init = true;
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
    if (m_SoundEvents.music == SOUND_MUSIC_STOP) {
        return;
    }
    float duration = seconds;
    if (GameTime_GetSpeed() != 0.0f && GameTime_GetSpeed() <= 1.0f) {
        duration = seconds / GameTime_GetSpeed();
    }
    m_SoundEvents.fade_out = true;
    m_SoundEvents.fade_seconds = X87_Ftol(duration);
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
    m_SoundEvents.music_stops = 0;
    m_SoundEvents.fade_out = false;
    m_SoundEvents.pause = SOUND_PAUSE_KEEP;
    m_SoundEvents.midi_init = false;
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
