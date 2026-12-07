#include "core/audio/playback.h"

#include "core/audio/backend.h"
#include "core/audio/mixer.h"
#include "core/audio/sample.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <math.h>

// Holds the decoded frames and info of its sample, which stay fixed while
// the playback keeps the sample alive.
struct AUDIO_PLAYBACK {
    AUDIO_PLAYBACK *next;
    AUDIO_SAMPLE *sample;
    const float *pcm;
    size_t count;
    AUDIO_INFO info;
    AUDIO_PLAY_OPTIONS options;
    double position;
    bool paused;
    bool finished;
};

static AUDIO_PLAYBACK *m_Playbacks;

static void M_Mix(
    AUDIO_PLAYBACK *const playback, float *const out, const uint32_t frames)
{
    const bool silent = playback->paused || playback->finished;
    if (silent || Audio_IsGroupPaused(playback->options.group)) {
        return;
    }
    const float *const pcm = playback->pcm;
    const double count = (double)playback->count;
    const AUDIO_LOOP loop = playback->options.loop;
    // Maps the loop from source frames to the resampled frames.
    const double scale = (double)AUDIO_OUTPUT_RATE / playback->info.sample_rate;
    const double limit =
        loop.enabled ? MIN((double)loop.end * scale, count) : count;
    const double begin = MIN((double)loop.begin * scale, MAX(limit - 1.0, 0.0));
    const double step = playback->options.pitch;
    const float left = Audio_GetGain(&playback->options, 0);
    const float right = Audio_GetGain(&playback->options, 1);
    for (uint32_t i = 0; i < frames; i++) {
        if (playback->position >= limit) {
            if (!loop.enabled) {
                playback->finished = true;
                break;
            }
            playback->position =
                begin + fmod(playback->position - begin, limit - begin);
        }
        const size_t at = (size_t)playback->position;
        size_t next = at + 1;
        if ((double)next >= limit) {
            next = loop.enabled ? (size_t)begin : at;
        }
        const float fraction = (float)(playback->position - (double)at);
        const float *const a = pcm + at * 2;
        const float *const b = pcm + next * 2;
        out[i * 2] += (a[0] + (b[0] - a[0]) * fraction) * left;
        out[i * 2 + 1] += (a[1] + (b[1] - a[1]) * fraction) * right;
        playback->position += step;
    }
    if (!loop.enabled && playback->position >= limit) {
        playback->finished = true;
    }
}

RESULT AudioPlayback_Start(
    AUDIO_SAMPLE *const sample, const AUDIO_PLAY_OPTIONS *const options,
    AUDIO_PLAYBACK **const out)
{
    *out = nullptr;
    MUST(Audio_CheckOptions(options));
    AUDIO_INFO info;
    MUST(AudioSample_GetInfo(sample, &info));
    MUST(Audio_CheckLoop(options->loop, &info));
    AUDIO_PLAYBACK *const playback = Mem_AllocZ(sizeof(*playback));
    playback->sample = sample;
    playback->info = info;
    playback->options = *options;
    Audio_Lock();
    AudioSample_Hold(sample, &playback->pcm, &playback->count);
    playback->finished = playback->count == 0;
    playback->next = m_Playbacks;
    m_Playbacks = playback;
    Audio_Unlock();
    *out = playback;
    return OK;
}

bool AudioPlayback_IsFinished(const AUDIO_PLAYBACK *const playback)
{
    Audio_Lock();
    const bool finished = playback->finished;
    Audio_Unlock();
    return finished;
}

void AudioPlayback_Restart(AUDIO_PLAYBACK *const playback)
{
    Audio_Lock();
    playback->position = 0.0;
    playback->paused = false;
    playback->finished = playback->count == 0;
    Audio_Unlock();
}

void AudioPlayback_Stop(AUDIO_PLAYBACK *const playback)
{
    Audio_Lock();
    playback->finished = true;
    Audio_Unlock();
}

void AudioPlayback_SetPaused(AUDIO_PLAYBACK *const playback, const bool paused)
{
    Audio_Lock();
    playback->paused = paused;
    Audio_Unlock();
}

RESULT AudioPlayback_SetVolume(
    AUDIO_PLAYBACK *const playback, const float volume)
{
    MUST(Audio_CheckVolume(volume));
    Audio_Lock();
    playback->options.volume = volume;
    Audio_Unlock();
    return OK;
}

RESULT AudioPlayback_SetPan(AUDIO_PLAYBACK *const playback, const float pan)
{
    MUST(Audio_CheckPan(pan));
    Audio_Lock();
    playback->options.pan = pan;
    Audio_Unlock();
    return OK;
}

RESULT AudioPlayback_SetPitch(AUDIO_PLAYBACK *const playback, const float pitch)
{
    MUST(Audio_CheckPitch(pitch));
    Audio_Lock();
    playback->options.pitch = pitch;
    Audio_Unlock();
    return OK;
}

RESULT AudioPlayback_SetLoop(
    AUDIO_PLAYBACK *const playback, const AUDIO_LOOP loop)
{
    MUST(Audio_CheckLoop(loop, &playback->info));
    Audio_Lock();
    playback->options.loop = loop;
    Audio_Unlock();
    return OK;
}

void AudioPlayback_Destroy(AUDIO_PLAYBACK *const playback)
{
    if (playback == nullptr) {
        return;
    }
    Audio_Lock();
    AUDIO_PLAYBACK **link = &m_Playbacks;
    while (*link != playback) {
        link = &(*link)->next;
    }
    *link = playback->next;
    AudioSample_Drop(playback->sample);
    Audio_Unlock();
    Mem_Free(playback);
}

void AudioPlayback_MixAll(float *const out, const uint32_t frames)
{
    for (AUDIO_PLAYBACK *at = m_Playbacks; at != nullptr; at = at->next) {
        M_Mix(at, out, frames);
    }
}

void AudioPlayback_DestroyAll(void)
{
    while (m_Playbacks != nullptr) {
        AUDIO_PLAYBACK *const playback = m_Playbacks;
        m_Playbacks = playback->next;
        Mem_Free(playback);
    }
}
