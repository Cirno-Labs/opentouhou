#pragma once

#include "core/audio/decoder.h"
#include "core/audio/resampler.h"
#include "core/audio/types.h"
#include "core/base/result.h"
#include "core/io/reader.h"

// Reads, decodes and resamples one source to the output rate on the
// decoder thread, a block at a time, for a sample or a stream. The owner
// fills in the source (path or reader, raw format) and calls Open first.

typedef struct {
    READER reader;
    char *path;
    // Set for raw PCM in pcm_format, which AudioDecoder_OpenPcm reads.
    bool raw;
    AUDIO_PCM_FORMAT pcm_format;
    AUDIO_DECODER *decoder;
    const float *frames;
    uint32_t count;
    uint32_t offset;
    uint64_t position;
    bool opened;
    bool eof;
    AUDIO_RESAMPLER *resampler;
    // Holds resampled frames at the output rate, each with its source frame.
    const float *output;
    const uint64_t *output_positions;
    uint32_t output_count;
    uint32_t output_offset;
    bool flushed;
} AUDIO_JOB;

// Fails unless the reader owns its data and has no error.
RESULT AudioJob_CheckReader(const READER *reader);

// Opens the decoder and the resampler once. Close releases both, the
// reader and the path.
RESULT AudioJob_Open(AUDIO_JOB *job);
void AudioJob_Close(AUDIO_JOB *job);

// Resamples the next source block into output, or flushes the resampler
// at the source end.
RESULT AudioJob_Feed(AUDIO_JOB *job);

// Seeks to a source position and drops the resampler history.
RESULT AudioJob_Restart(AUDIO_JOB *job, uint64_t position);

// Reads and resamples the next source frames, jumping to the loop begin at
// the loop end, so that the resampler sees one continuous signal.
RESULT AudioJob_FeedLoop(AUDIO_JOB *job, AUDIO_LOOP loop);
