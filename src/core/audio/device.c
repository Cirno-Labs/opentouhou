#include "core/audio/device.h"

#include "core/audio/backend.h"
#include "core/audio/live.h"
#include "core/audio/mixer.h"
#include "core/audio/playback.h"
#include "core/audio/sample.h"
#include "core/audio/stream.h"

#include <SDL3/SDL.h>
#include <stdatomic.h>
#include <string.h>

static SDL_Thread *m_Worker;
static atomic_bool m_Stop;

static int M_Worker(void *const user)
{
    while (!atomic_load(&m_Stop)) {
        bool work = AudioSample_Pump();
        work = AudioStream_Pump() || work;
        if (!work) {
            SDL_Delay(1);
        }
    }
    return 0;
}

RESULT Audio_Init(void)
{
    MUST(Audio_OpenMixer());
    atomic_store(&m_Stop, false);
    m_Worker = SDL_CreateThread(M_Worker, "audio decoder", nullptr);
    if (m_Worker == nullptr) {
        Audio_CloseMixer();
        return FAIL("Cannot start audio decoder: %s", SDL_GetError());
    }
    const RESULT result = AudioBackend_Init();
    if (!IS_OK(result)) {
        Audio_Shutdown();
    }
    return result;
}

void Audio_Shutdown(void)
{
    if (m_Worker == nullptr) {
        return;
    }
    AudioBackend_Shutdown();
    atomic_store(&m_Stop, true);
    SDL_WaitThread(m_Worker, nullptr);
    m_Worker = nullptr;
    AudioPlayback_DestroyAll();
    AudioSample_FreeAll();
    AudioStream_FreeAll();
    AudioLive_DestroyAll();
    Audio_CloseMixer();
}

bool Audio_IsInitialized(void)
{
    return m_Worker != nullptr;
}

bool AudioBackend_Mix(float *const out, const uint32_t frames)
{
    memset(out, 0, (size_t)frames * 2 * sizeof(float));
    if (!Audio_TryLock()) {
        return false;
    }
    AudioPlayback_MixAll(out, frames);
    AudioStream_MixAll(out, frames);
    AudioLive_MixAll(out, frames);
    Audio_Unlock();
    return true;
}
