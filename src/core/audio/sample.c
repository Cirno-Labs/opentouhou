#include "core/audio/sample.h"

#include "core/audio/job.h"
#include "core/audio/mixer.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"

#include <SDL3/SDL.h>
#include <stdatomic.h>
#include <string.h>

struct AUDIO_SAMPLE {
    AUDIO_SAMPLE *next;
    AUDIO_JOB job;
    AUDIO_LOAD_STATE state;
    AUDIO_INFO info;
    char *error;
    float *pcm;
    size_t count;
    size_t capacity;
    size_t references;
    atomic_int *release_signal;
};

static AUDIO_SAMPLE *m_Samples;

static void M_Free(AUDIO_SAMPLE *const sample)
{
    atomic_int *const released = sample->release_signal;
    AudioJob_Close(&sample->job);
    Mem_Free(sample->error);
    Mem_Free(sample->pcm);
    Mem_Free(sample);
    if (released != nullptr) {
        atomic_fetch_add(released, 1);
    }
}

static void M_Fail(AUDIO_SAMPLE *const sample, const RESULT result)
{
    Audio_Lock();
    sample->error = Str_Dup(result.message);
    sample->state = AUDIO_FAILED;
    Audio_Unlock();
    Result_Ignore(result);
    AudioJob_Close(&sample->job);
}

static RESULT M_Append(AUDIO_SAMPLE *const sample, AUDIO_JOB *const job)
{
    const uint32_t count = job->output_count - job->output_offset;
    if (count == 0) {
        return OK;
    }
    const size_t maximum = SIZE_MAX / (2 * sizeof(float));
    FAIL_IF(
        sample->count > maximum - count, "Decoded audio sample is too large");
    if (sample->count + count > sample->capacity) {
        const size_t required = sample->count + count;
        sample->capacity = sample->capacity > maximum / 2
            ? required
            : MAX(required, MAX((size_t)4096, sample->capacity * 2));
        sample->pcm =
            Mem_ReallocArr(sample->pcm, sample->capacity, 2 * sizeof(float));
    }
    memcpy(
        sample->pcm + sample->count * 2, job->output + job->output_offset * 2,
        count * 2 * sizeof(float));
    sample->count += count;
    job->output_offset = job->output_count;
    return OK;
}

static bool M_Pump(AUDIO_SAMPLE *const sample)
{
    AUDIO_JOB *const job = &sample->job;
    RESULT result = AudioJob_Open(job);
    if (IS_OK(result)) {
        result = AudioJob_Feed(job);
    }
    if (IS_OK(result)) {
        result = M_Append(sample, job);
    }
    if (!IS_OK(result)) {
        M_Fail(sample, result);
        return true;
    }
    if (job->eof) {
        AUDIO_INFO info = AudioDecoder_GetInfo(job->decoder);
        info.length = job->position;
        info.length_known = true;
        AudioJob_Close(job);
        Audio_Lock();
        sample->info = info;
        sample->state = AUDIO_READY;
        Audio_Unlock();
    }
    return true;
}

static RESULT M_LoadResult(
    const AUDIO_LOAD_STATE state, const char *const error)
{
    FAIL_IF(state == AUDIO_LOADING, "Audio loading is incomplete");
    FAIL_IF(state == AUDIO_FAILED, "%s", error);
    return OK;
}

static void M_Add(AUDIO_SAMPLE *const sample)
{
    sample->references = 1;
    Audio_Lock();
    sample->next = m_Samples;
    m_Samples = sample;
    Audio_Unlock();
}

RESULT AudioSample_LoadFile(const char *const path, AUDIO_SAMPLE **const out)
{
    *out = nullptr;
    MUST(Audio_CheckMixer());
    FAIL_IF(path == nullptr || path[0] == '\0', "Missing audio path");
    AUDIO_SAMPLE *const sample = Mem_AllocZ(sizeof(*sample));
    sample->job.path = Str_Dup(path);
    M_Add(sample);
    *out = sample;
    return OK;
}

RESULT AudioSample_Load(READER *const reader, AUDIO_SAMPLE **const out)
{
    *out = nullptr;
    MUST(Audio_CheckMixer());
    MUST(AudioJob_CheckReader(reader));
    AUDIO_SAMPLE *const sample = Mem_AllocZ(sizeof(*sample));
    sample->job.reader = *reader;
    *reader = (READER) {};
    M_Add(sample);
    *out = sample;
    return OK;
}

AUDIO_LOAD_STATE AudioSample_GetState(const AUDIO_SAMPLE *const sample)
{
    Audio_Lock();
    const AUDIO_LOAD_STATE state = sample->state;
    Audio_Unlock();
    return state;
}

RESULT AudioSample_GetResult(const AUDIO_SAMPLE *const sample)
{
    Audio_Lock();
    const RESULT result = M_LoadResult(sample->state, sample->error);
    Audio_Unlock();
    return result;
}

RESULT AudioSample_GetInfo(
    const AUDIO_SAMPLE *const sample, AUDIO_INFO *const out)
{
    Audio_Lock();
    const RESULT result = M_LoadResult(sample->state, sample->error);
    if (IS_OK(result)) {
        *out = sample->info;
    }
    Audio_Unlock();
    return result;
}

void AudioSample_Free(AUDIO_SAMPLE *const sample)
{
    AudioSample_FreeEach(&sample, 1);
}

void AudioSample_FreeEach(
    AUDIO_SAMPLE *const *const samples, const size_t count)
{
    atomic_int released = 0;
    int waiting = 0;
    Audio_Lock();
    for (size_t i = 0; i < count; i++) {
        AUDIO_SAMPLE *const sample = samples[i];
        if (sample != nullptr && --sample->references == 0) {
            sample->release_signal = &released;
            waiting++;
        }
    }
    Audio_Unlock();
    while (atomic_load(&released) < waiting) {
        SDL_Delay(1);
    }
}

void AudioSample_Hold(
    AUDIO_SAMPLE *const sample, const float **const pcm, size_t *const count)
{
    sample->references++;
    *pcm = sample->pcm;
    *count = sample->count;
}

void AudioSample_Drop(AUDIO_SAMPLE *const sample)
{
    sample->references--;
}

bool AudioSample_Pump(void)
{
    bool work = false;
    Audio_Lock();
    AUDIO_SAMPLE **link = &m_Samples;
    while (*link != nullptr) {
        AUDIO_SAMPLE *const sample = *link;
        if (sample->references == 0) {
            *link = sample->next;
            Audio_Unlock();
            M_Free(sample);
            Audio_Lock();
            work = true;
        } else {
            link = &sample->next;
            if (sample->state == AUDIO_LOADING) {
                Audio_Unlock();
                work = M_Pump(sample) || work;
                Audio_Lock();
            }
        }
    }
    Audio_Unlock();
    return work;
}

void AudioSample_FreeAll(void)
{
    while (m_Samples != nullptr) {
        AUDIO_SAMPLE *const sample = m_Samples;
        m_Samples = sample->next;
        M_Free(sample);
    }
}
