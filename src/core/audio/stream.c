#include "core/audio/stream.h"

#include "core/audio/backend.h"
#include "core/audio/job.h"
#include "core/audio/mixer.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdatomic.h>

#define STREAM_CAPACITY 32768
#define STREAM_PREFILL 4096

struct AUDIO_STREAM {
    AUDIO_STREAM *next;
    AUDIO_JOB job;
    AUDIO_LOAD_STATE state;
    AUDIO_INFO info;
    char *error;
    AUDIO_PLAY_OPTIONS options;
    float *pcm;
    uint64_t *positions;
    uint64_t read;
    uint64_t write;
    double phase;
    uint64_t position;
    uint64_t requested_position;
    uint64_t generation;
    uint64_t worker_generation;
    uint64_t configuration;
    bool paused;
    bool finished;
    bool disposed;
    atomic_bool *release_signal;
    bool eof;
    float fade_start;
    float fade_end;
    uint64_t fade_frames;
    uint64_t fade_position;
    bool fade_stop;
};

static AUDIO_STREAM *m_Streams;

static RESULT M_CheckPitch(const float pitch)
{
    MUST(Audio_CheckPitch(pitch));
    FAIL_IF(
        (double)pitch > STREAM_CAPACITY - 2,
        "Audio stream playback rate exceeds the buffer capacity");
    return OK;
}

static void M_Free(AUDIO_STREAM *const stream)
{
    atomic_bool *const released = stream->release_signal;
    AudioJob_Close(&stream->job);
    Mem_Free(stream->error);
    Mem_Free(stream->pcm);
    Mem_Free(stream->positions);
    Mem_Free(stream);
    if (released != nullptr) {
        atomic_store(released, true);
    }
}

static void M_Fail(
    AUDIO_STREAM *const stream, const uint64_t generation,
    const uint64_t configuration, const RESULT result)
{
    Audio_Lock();
    if (stream->generation == generation
        && stream->configuration == configuration && !stream->disposed) {
        Mem_Free(stream->error);
        stream->error = Str_Dup(result.message);
        stream->state = AUDIO_FAILED;
        stream->paused = true;
        stream->finished = true;
    }
    Audio_Unlock();
    Result_Ignore(result);
}

static bool M_Pump(AUDIO_STREAM *const stream)
{
    Audio_Lock();
    const uint64_t generation = stream->generation;
    const uint64_t configuration = stream->configuration;
    const uint64_t desired = stream->requested_position;
    const AUDIO_LOOP loop = stream->options.loop;
    const uint64_t available = stream->write - stream->read;
    const bool needs_seek = stream->worker_generation != generation;
    const bool full = available == STREAM_CAPACITY;
    Audio_Unlock();
    if (full && !needs_seek) {
        return false;
    }
    AUDIO_JOB *const job = &stream->job;
    RESULT result = AudioJob_Open(job);
    if (!IS_OK(result)) {
        M_Fail(stream, generation, configuration, result);
        return true;
    }
    const AUDIO_INFO info = AudioDecoder_GetInfo(job->decoder);
    result = Audio_CheckLoop(loop, &info);
    if (IS_OK(result)) {
        Audio_Lock();
        const float pitch = stream->options.pitch;
        Audio_Unlock();
        result = M_CheckPitch(pitch);
    }
    if (!IS_OK(result)) {
        M_Fail(stream, generation, configuration, result);
        return true;
    }
    if (needs_seek) {
        result = AudioJob_Restart(job, desired);
        if (!IS_OK(result)) {
            M_Fail(stream, generation, configuration, result);
            return true;
        }
        Audio_Lock();
        stream->worker_generation = generation;
        if (stream->generation == generation) {
            stream->read = 0;
            stream->write = 0;
            stream->phase = 0.0;
            stream->position = desired;
            stream->eof = false;
            stream->info = info;
        }
        Audio_Unlock();
    }
    const uint64_t fed = job->position;
    const bool flushed = job->flushed;
    if (job->output_offset == job->output_count) {
        result = AudioJob_FeedLoop(job, loop);
        if (!IS_OK(result)) {
            M_Fail(stream, generation, configuration, result);
            return true;
        }
    }
    const bool progress = job->position != fed || job->flushed != flushed;
    Audio_Lock();
    if (stream->generation != generation || stream->disposed) {
        Audio_Unlock();
        return true;
    }
    const uint64_t space = STREAM_CAPACITY - (stream->write - stream->read);
    const uint32_t count = (uint32_t)MIN(
        (uint64_t)(job->output_count - job->output_offset), space);
    for (uint32_t i = 0; i < count; i++) {
        const size_t at = (size_t)((stream->write + i) % STREAM_CAPACITY);
        const uint32_t from = job->output_offset + i;
        stream->pcm[at * 2] = job->output[from * 2];
        stream->pcm[at * 2 + 1] = job->output[from * 2 + 1];
        stream->positions[at] = job->output_positions[from];
    }
    stream->write += count;
    job->output_offset += count;
    stream->eof = job->flushed && job->output_offset == job->output_count;
    if (stream->state == AUDIO_LOADING
        && (stream->write - stream->read >= STREAM_PREFILL || stream->eof)) {
        stream->state = AUDIO_READY;
    }
    Audio_Unlock();
    return count != 0 || progress || needs_seek;
}

static RESULT M_LoadResult(
    const AUDIO_LOAD_STATE state, const char *const error)
{
    FAIL_IF(state == AUDIO_LOADING, "Audio loading is incomplete");
    FAIL_IF(state == AUDIO_FAILED, "%s", error);
    return OK;
}

static void M_Mix(
    AUDIO_STREAM *const stream, float *const out, const uint32_t frames)
{
    if (stream->disposed || stream->paused || stream->finished
        || stream->state != AUDIO_READY
        || Audio_IsGroupPaused(stream->options.group)) {
        return;
    }
    const double step = stream->options.pitch;
    for (uint32_t i = 0; i < frames; i++) {
        const uint64_t available = stream->write - stream->read;
        const double advance = stream->phase + step;
        if (available == 0 && stream->eof) {
            stream->finished = true;
            break;
        }
        if (available == 0 || (!stream->eof && advance > (double)available)
            || (!stream->eof && stream->phase != 0.0 && available < 2)) {
            break;
        }
        const size_t at = (size_t)(stream->read % STREAM_CAPACITY);
        const size_t next = available > 1 ? (at + 1) % STREAM_CAPACITY : at;
        const float fraction = (float)stream->phase;
        const float *const a = stream->pcm + at * 2;
        const float *const b = stream->pcm + next * 2;
        const float left = Audio_GetGain(&stream->options, 0);
        const float right = Audio_GetGain(&stream->options, 1);
        out[i * 2] += (a[0] + (b[0] - a[0]) * fraction) * left;
        out[i * 2 + 1] += (a[1] + (b[1] - a[1]) * fraction) * right;
        const uint64_t consumed =
            (uint64_t)MIN(floor(advance), (double)available);
        stream->phase = advance - floor(advance);
        stream->read += consumed;
        if (consumed != 0) {
            stream->position = stream->read < stream->write
                ? stream->positions[stream->read % STREAM_CAPACITY]
                : stream->positions[(stream->read - 1) % STREAM_CAPACITY] + 1;
        }
        if (stream->fade_frames != 0) {
            stream->fade_position++;
            const float progress =
                (float)((double)stream->fade_position / stream->fade_frames);
            stream->options.volume = stream->fade_start
                + (stream->fade_end - stream->fade_start) * progress;
            if (stream->fade_position == stream->fade_frames) {
                stream->options.volume = stream->fade_end;
                stream->fade_frames = 0;
                if (stream->fade_stop) {
                    stream->finished = true;
                    stream->paused = true;
                    break;
                }
            }
        }
        if (stream->read == stream->write && stream->eof) {
            stream->finished = true;
            break;
        }
    }
}

static AUDIO_STREAM *M_Create(const AUDIO_PLAY_OPTIONS *const options)
{
    AUDIO_STREAM *const stream = Mem_AllocZ(sizeof(*stream));
    stream->pcm = Mem_AllocArr(STREAM_CAPACITY, 2 * sizeof(float));
    stream->positions = Mem_AllocArr(STREAM_CAPACITY, sizeof(uint64_t));
    stream->options = *options;
    stream->paused = true;
    stream->generation = 1;
    return stream;
}

static void M_Add(AUDIO_STREAM *const stream)
{
    Audio_Lock();
    stream->next = m_Streams;
    m_Streams = stream;
    Audio_Unlock();
}

RESULT AudioStream_LoadFile(
    const char *const path, const AUDIO_PLAY_OPTIONS *const options,
    AUDIO_STREAM **const out)
{
    *out = nullptr;
    MUST(Audio_CheckMixer());
    MUST(Audio_CheckOptions(options));
    FAIL_IF(path == nullptr || path[0] == '\0', "Missing audio path");
    AUDIO_STREAM *const stream = M_Create(options);
    stream->job.path = Str_Dup(path);
    M_Add(stream);
    *out = stream;
    return OK;
}

RESULT AudioStream_Load(
    READER *const reader, const AUDIO_PLAY_OPTIONS *const options,
    AUDIO_STREAM **const out)
{
    *out = nullptr;
    MUST(Audio_CheckMixer());
    MUST(Audio_CheckOptions(options));
    MUST(AudioJob_CheckReader(reader));
    AUDIO_STREAM *const stream = M_Create(options);
    stream->job.reader = *reader;
    *reader = (READER) {};
    M_Add(stream);
    *out = stream;
    return OK;
}

RESULT AudioStream_LoadPcm(
    READER *const reader, const AUDIO_PCM_FORMAT format,
    const AUDIO_PLAY_OPTIONS *const options, AUDIO_STREAM **const out)
{
    *out = nullptr;
    MUST(Audio_CheckMixer());
    MUST(Audio_CheckOptions(options));
    MUST(AudioJob_CheckReader(reader));
    MUST(AudioDecoder_CheckPcm(Reader_Size(reader), format));
    AUDIO_STREAM *const stream = M_Create(options);
    stream->job.reader = *reader;
    stream->job.raw = true;
    stream->job.pcm_format = format;
    *reader = (READER) {};
    M_Add(stream);
    *out = stream;
    return OK;
}

AUDIO_LOAD_STATE AudioStream_GetState(const AUDIO_STREAM *const stream)
{
    Audio_Lock();
    const AUDIO_LOAD_STATE state = stream->state;
    Audio_Unlock();
    return state;
}

RESULT AudioStream_GetResult(const AUDIO_STREAM *const stream)
{
    Audio_Lock();
    const RESULT result = M_LoadResult(stream->state, stream->error);
    Audio_Unlock();
    return result;
}

RESULT AudioStream_GetInfo(
    const AUDIO_STREAM *const stream, AUDIO_INFO *const out)
{
    Audio_Lock();
    const RESULT result = M_LoadResult(stream->state, stream->error);
    if (IS_OK(result)) {
        *out = stream->info;
    }
    Audio_Unlock();
    return result;
}

RESULT AudioStream_Play(AUDIO_STREAM *const stream)
{
    Audio_Lock();
    const RESULT result = M_LoadResult(stream->state, stream->error);
    if (IS_OK(result)) {
        stream->paused = false;
        stream->finished = false;
    }
    Audio_Unlock();
    return result;
}

void AudioStream_SetPaused(AUDIO_STREAM *const stream, const bool paused)
{
    Audio_Lock();
    if (stream->state == AUDIO_READY) {
        stream->paused = paused;
    }
    Audio_Unlock();
}

void AudioStream_Stop(AUDIO_STREAM *const stream)
{
    Audio_Lock();
    stream->paused = true;
    stream->finished = true;
    Audio_Unlock();
}

bool AudioStream_IsFinished(const AUDIO_STREAM *const stream)
{
    Audio_Lock();
    const bool finished = stream->finished;
    Audio_Unlock();
    return finished;
}

RESULT AudioStream_SetVolume(AUDIO_STREAM *const stream, const float volume)
{
    MUST(Audio_CheckVolume(volume));
    Audio_Lock();
    stream->options.volume = volume;
    stream->fade_frames = 0;
    Audio_Unlock();
    return OK;
}

RESULT AudioStream_SetPan(AUDIO_STREAM *const stream, const float pan)
{
    MUST(Audio_CheckPan(pan));
    Audio_Lock();
    stream->options.pan = pan;
    Audio_Unlock();
    return OK;
}

RESULT AudioStream_SetPitch(AUDIO_STREAM *const stream, const float pitch)
{
    MUST(Audio_CheckPitch(pitch));
    Audio_Lock();
    const RESULT result = M_CheckPitch(pitch);
    if (IS_OK(result)) {
        stream->options.pitch = pitch;
        stream->configuration++;
    }
    Audio_Unlock();
    return result;
}

RESULT AudioStream_SetLoop(AUDIO_STREAM *const stream, const AUDIO_LOOP loop)
{
    Audio_Lock();
    const RESULT result = Audio_CheckLoop(
        loop, stream->info.sample_rate != 0 ? &stream->info : nullptr);
    if (IS_OK(result)) {
        stream->options.loop = loop;
        stream->configuration++;
    }
    Audio_Unlock();
    return result;
}

RESULT AudioStream_Seek(AUDIO_STREAM *const stream, const uint64_t position)
{
    Audio_Lock();
    if (stream->state == AUDIO_FAILED
        || (stream->info.length_known && position > stream->info.length)) {
        Audio_Unlock();
        return FAIL("Cannot seek this audio stream to the requested position");
    }
    stream->requested_position = position;
    stream->generation++;
    stream->paused = true;
    stream->finished = false;
    stream->state = AUDIO_LOADING;
    Audio_Unlock();
    return OK;
}

uint64_t AudioStream_GetPosition(const AUDIO_STREAM *const stream)
{
    Audio_Lock();
    const uint64_t position = stream->position;
    Audio_Unlock();
    return position;
}

RESULT AudioStream_Fade(
    AUDIO_STREAM *const stream, const float volume, const double seconds,
    const bool stop_after)
{
    MUST(Audio_CheckVolume(volume));
    FAIL_IF(
        !isfinite(seconds) || seconds < 0.0
            || seconds >= (double)UINT64_MAX / AUDIO_OUTPUT_RATE,
        "Invalid audio fade duration");
    Audio_Lock();
    stream->fade_start = stream->options.volume;
    stream->fade_end = volume;
    stream->fade_frames = (uint64_t)(seconds * AUDIO_OUTPUT_RATE);
    stream->fade_position = 0;
    stream->fade_stop = stop_after;
    if (stream->fade_frames == 0) {
        stream->options.volume = volume;
        if (stop_after) {
            stream->finished = true;
            stream->paused = true;
        }
    }
    Audio_Unlock();
    return OK;
}

void AudioStream_Free(AUDIO_STREAM *const stream)
{
    if (stream == nullptr) {
        return;
    }
    atomic_bool released = false;
    Audio_Lock();
    stream->release_signal = &released;
    stream->disposed = true;
    Audio_Unlock();
    while (!atomic_load(&released)) {
        SDL_Delay(1);
    }
}

bool AudioStream_Pump(void)
{
    bool work = false;
    Audio_Lock();
    AUDIO_STREAM **link = &m_Streams;
    while (*link != nullptr) {
        AUDIO_STREAM *const stream = *link;
        if (stream->disposed) {
            *link = stream->next;
            Audio_Unlock();
            M_Free(stream);
            Audio_Lock();
            work = true;
        } else {
            link = &stream->next;
            if (stream->state != AUDIO_FAILED) {
                Audio_Unlock();
                work = M_Pump(stream) || work;
                Audio_Lock();
            }
        }
    }
    Audio_Unlock();
    return work;
}

void AudioStream_MixAll(float *const out, const uint32_t frames)
{
    for (AUDIO_STREAM *at = m_Streams; at != nullptr; at = at->next) {
        M_Mix(at, out, frames);
    }
}

void AudioStream_FreeAll(void)
{
    while (m_Streams != nullptr) {
        AUDIO_STREAM *const stream = m_Streams;
        m_Streams = stream->next;
        M_Free(stream);
    }
}
