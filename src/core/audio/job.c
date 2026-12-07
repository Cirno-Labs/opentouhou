#include "core/audio/job.h"

#include "core/base/memory.h"
#include "core/base/utils.h"

#define WORK_FRAMES 1024

RESULT AudioJob_CheckReader(const READER *const reader)
{
    FAIL_IF(reader == nullptr, "Missing audio reader");
    FAIL_IF(
        !Reader_IsOwned(reader),
        "Audio requires an independently owned reader");
    return Reader_Result(reader);
}

void AudioJob_Close(AUDIO_JOB *const job)
{
    AudioDecoder_Close(job->decoder);
    job->decoder = nullptr;
    AudioResampler_Destroy(job->resampler);
    job->resampler = nullptr;
    job->output_count = 0;
    job->output_offset = 0;
    Reader_Close(&job->reader);
    Mem_Free(job->path);
    job->path = nullptr;
    job->frames = nullptr;
    job->count = 0;
    job->offset = 0;
}

RESULT AudioJob_Open(AUDIO_JOB *const job)
{
    if (job->opened) {
        return OK;
    }
    if (job->path != nullptr) {
        MUST(Reader_OpenFile(&job->reader, job->path));
    }
    if (job->raw) {
        MUST(
            AudioDecoder_OpenPcm(&job->reader, job->pcm_format, &job->decoder));
    } else {
        MUST(AudioDecoder_Open(&job->reader, &job->decoder));
    }
    MUST(AudioResampler_Create(
        AudioDecoder_GetInfo(job->decoder).sample_rate, &job->resampler));
    job->opened = true;
    return OK;
}

static RESULT M_Read(AUDIO_JOB *const job)
{
    if (job->offset < job->count || job->eof) {
        return OK;
    }
    job->offset = 0;
    job->count = 0;
    MUST(AudioDecoder_Read(job->decoder, &job->frames, &job->count));
    job->eof = job->count == 0;
    return OK;
}

static RESULT M_Seek(AUDIO_JOB *const job, const uint64_t position)
{
    MUST(AudioDecoder_Seek(job->decoder, position));
    job->position = position;
    job->offset = 0;
    job->count = 0;
    job->eof = false;
    return OK;
}

static RESULT M_Convert(AUDIO_JOB *const job, const uint32_t count)
{
    MUST(AudioResampler_Convert(
        job->resampler, job->frames + (size_t)job->offset * 2, count,
        job->position, &job->output, &job->output_positions,
        &job->output_count));
    job->output_offset = 0;
    job->offset += count;
    job->position += count;
    return OK;
}

static RESULT M_Flush(AUDIO_JOB *const job)
{
    MUST(AudioResampler_Convert(
        job->resampler, nullptr, 0, 0, &job->output, &job->output_positions,
        &job->output_count));
    job->output_offset = 0;
    job->flushed = true;
    return OK;
}

RESULT AudioJob_Feed(AUDIO_JOB *const job)
{
    MUST(M_Read(job));
    if (job->eof) {
        return M_Flush(job);
    }
    return M_Convert(job, MIN(job->count - job->offset, WORK_FRAMES));
}

RESULT AudioJob_Restart(AUDIO_JOB *const job, const uint64_t position)
{
    MUST(M_Seek(job, position));
    job->output_count = 0;
    job->output_offset = 0;
    job->flushed = false;
    return AudioResampler_Reset(job->resampler);
}

RESULT AudioJob_FeedLoop(AUDIO_JOB *const job, const AUDIO_LOOP loop)
{
    if (job->flushed) {
        if (!loop.enabled) {
            return OK;
        }
        job->flushed = false;
        MUST(AudioResampler_Reset(job->resampler));
    }
    FAIL_IF(
        loop.enabled && job->eof && job->position < loop.end,
        "Audio loop exceeds the source length");
    if (loop.enabled && (job->position >= loop.end || job->eof)) {
        MUST(M_Seek(job, loop.begin));
    }
    MUST(M_Read(job));
    if (job->eof) {
        FAIL_IF(loop.enabled, "Audio loop reaches an empty source range");
        return M_Flush(job);
    }
    uint32_t count = MIN(job->count - job->offset, WORK_FRAMES);
    if (loop.enabled) {
        count = (uint32_t)MIN((uint64_t)count, loop.end - job->position);
    }
    return M_Convert(job, count);
}
