#include "core/audio/backend.h"
#include "core/base/utils.h"

#include <SDL3/SDL.h>

#define MIX_FRAMES 1024
#define M_MIX_WAIT_NS 5000000
#define M_MIX_RETRY_NS 100000

static SDL_AudioStream *m_Stream;
static bool m_AudioInitialized;
// Receives a copy of every frame handed to SDL when OPENTOUHOU_AUDIO_DUMP
// names a file: raw interleaved stereo floats, for tools/audio_gaps.
static SDL_IOStream *m_Dump;

static void M_Output(
    void *const user, SDL_AudioStream *const stream, const int additional,
    const int total)
{
    float buffer[MIX_FRAMES * 2];
    int remaining = additional / (int)(2 * sizeof(float));
    while (remaining > 0) {
        const uint32_t frames = (uint32_t)MIN(remaining, MIX_FRAMES);
        // The main thread holds the mixer lock only briefly, but a
        // preempted holder keeps it for a whole time slice. Pushing the
        // silence of a failed mix then plays as a click, so the mix waits
        // up to M_MIX_WAIT_NS for the lock before falling back to it.
        bool mixed = AudioBackend_Mix(buffer, frames);
        for (uint64_t waited = 0; !mixed && waited < M_MIX_WAIT_NS;
             waited += M_MIX_RETRY_NS) {
            SDL_DelayNS(M_MIX_RETRY_NS);
            mixed = AudioBackend_Mix(buffer, frames);
        }
        if (!SDL_PutAudioStreamData(
                stream, buffer, (int)(frames * 2 * sizeof(float)))) {
            break;
        }
        if (m_Dump != nullptr) {
            SDL_WriteIO(m_Dump, buffer, frames * 2 * sizeof(float));
        }
        remaining -= (int)frames;
    }
}

RESULT AudioBackend_Init(void)
{
    FAIL_IF(
        !SDL_InitSubSystem(SDL_INIT_AUDIO), "Cannot initialize audio: %s",
        SDL_GetError());
    m_AudioInitialized = true;
    const char *const dump = SDL_getenv("OPENTOUHOU_AUDIO_DUMP");
    if (dump != nullptr) {
        m_Dump = SDL_IOFromFile(dump, "wb");
    }
    const SDL_AudioSpec format = {
        .format = SDL_AUDIO_F32,
        .channels = 2,
        .freq = AUDIO_OUTPUT_RATE,
    };
    m_Stream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, M_Output, nullptr);
    if (m_Stream == nullptr) {
        const RESULT result =
            FAIL("Cannot open audio output: %s", SDL_GetError());
        AudioBackend_Shutdown();
        return result;
    }
    if (!SDL_ResumeAudioStreamDevice(m_Stream)) {
        const RESULT result =
            FAIL("Cannot start audio output: %s", SDL_GetError());
        AudioBackend_Shutdown();
        return result;
    }
    return OK;
}

void AudioBackend_Shutdown(void)
{
    if (m_Stream != nullptr) {
        SDL_DestroyAudioStream(m_Stream);
        m_Stream = nullptr;
    }
    if (m_Dump != nullptr) {
        SDL_CloseIO(m_Dump);
        m_Dump = nullptr;
    }
    if (m_AudioInitialized) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        m_AudioInitialized = false;
    }
}
