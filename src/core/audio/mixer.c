#include "core/audio/mixer.h"

#include "core/base/utils.h"

#include <SDL3/SDL.h>
#include <math.h>

typedef struct {
    float volume;
    bool muted;
    bool paused;
} AUDIO_GROUP_STATE;

static SDL_Mutex *m_Mutex;
static AUDIO_GROUP_STATE m_Groups[AUDIO_GROUP_COUNT];
static float m_Volume;
static bool m_Muted;

RESULT Audio_OpenMixer(void)
{
    FAIL_IF(m_Mutex != nullptr, "Audio is already initialized");
    m_Mutex = SDL_CreateMutex();
    FAIL_IF(
        m_Mutex == nullptr, "Cannot create audio mutex: %s", SDL_GetError());
    m_Volume = 1.0f;
    m_Muted = false;
    for (int i = 0; i < AUDIO_GROUP_COUNT; i++) {
        m_Groups[i] = (AUDIO_GROUP_STATE) { .volume = 1.0f };
    }
    return OK;
}

void Audio_CloseMixer(void)
{
    SDL_DestroyMutex(m_Mutex);
    m_Mutex = nullptr;
}

RESULT Audio_CheckMixer(void)
{
    FAIL_IF(m_Mutex == nullptr, "Audio is not initialized");
    return OK;
}

void Audio_Lock(void)
{
    SDL_LockMutex(m_Mutex);
}

void Audio_Unlock(void)
{
    SDL_UnlockMutex(m_Mutex);
}

bool Audio_TryLock(void)
{
    return m_Mutex != nullptr && SDL_TryLockMutex(m_Mutex);
}

float Audio_GetGain(const AUDIO_PLAY_OPTIONS *const options, const int channel)
{
    const AUDIO_GROUP_STATE *const group = &m_Groups[options->group];
    if (m_Muted || group->muted) {
        return 0.0f;
    }
    const float balance = channel == 0 //
        ? MIN(1.0f, 1.0f - options->pan)
        : MIN(1.0f, 1.0f + options->pan);
    return m_Volume * group->volume * options->volume * balance;
}

bool Audio_IsGroupPaused(const AUDIO_GROUP group)
{
    return m_Groups[group].paused;
}

bool Audio_IsValidGroup(const AUDIO_GROUP group)
{
    return group >= AUDIO_GROUP_MUSIC && group <= AUDIO_GROUP_INTERFACE;
}

RESULT Audio_CheckVolume(const float volume)
{
    FAIL_IF(!isfinite(volume) || volume < 0.0f, "Invalid audio volume");
    return OK;
}

RESULT Audio_CheckPan(const float pan)
{
    FAIL_IF(!isfinite(pan) || pan < -1.0f || pan > 1.0f, "Invalid audio pan");
    return OK;
}

RESULT Audio_CheckPitch(const float pitch)
{
    FAIL_IF(!isfinite(pitch) || pitch <= 0.0f, "Invalid audio pitch");
    return OK;
}

RESULT Audio_CheckLoop(const AUDIO_LOOP loop, const AUDIO_INFO *const info)
{
    FAIL_IF(loop.enabled && loop.begin >= loop.end, "Invalid audio loop range");
    FAIL_IF(
        loop.enabled && info != nullptr && info->length_known
            && loop.end > info->length,
        "Audio loop exceeds the source length");
    return OK;
}

RESULT Audio_CheckOptions(const AUDIO_PLAY_OPTIONS *const options)
{
    FAIL_IF(options == nullptr, "Missing audio playback options");
    FAIL_IF(!Audio_IsValidGroup(options->group), "Invalid audio group");
    MUST(Audio_CheckVolume(options->volume));
    MUST(Audio_CheckPan(options->pan));
    MUST(Audio_CheckPitch(options->pitch));
    return Audio_CheckLoop(options->loop, nullptr);
}

RESULT Audio_SetMasterVolume(const float volume)
{
    MUST(Audio_CheckMixer());
    MUST(Audio_CheckVolume(volume));
    SDL_LockMutex(m_Mutex);
    m_Volume = volume;
    SDL_UnlockMutex(m_Mutex);
    return OK;
}

void Audio_SetMuted(const bool muted)
{
    SDL_LockMutex(m_Mutex);
    m_Muted = muted;
    SDL_UnlockMutex(m_Mutex);
}

RESULT Audio_SetGroupVolume(const AUDIO_GROUP group, const float volume)
{
    MUST(Audio_CheckMixer());
    MUST(Audio_CheckVolume(volume));
    FAIL_IF(!Audio_IsValidGroup(group), "Invalid audio group");
    SDL_LockMutex(m_Mutex);
    m_Groups[group].volume = volume;
    SDL_UnlockMutex(m_Mutex);
    return OK;
}

void Audio_SetGroupMuted(const AUDIO_GROUP group, const bool muted)
{
    if (Audio_IsValidGroup(group)) {
        SDL_LockMutex(m_Mutex);
        m_Groups[group].muted = muted;
        SDL_UnlockMutex(m_Mutex);
    }
}

void Audio_SetGroupPaused(const AUDIO_GROUP group, const bool paused)
{
    if (Audio_IsValidGroup(group)) {
        SDL_LockMutex(m_Mutex);
        m_Groups[group].paused = paused;
        SDL_UnlockMutex(m_Mutex);
    }
}
