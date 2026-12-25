#pragma once

#include "core/audio/types.h"
#include "core/base/result.h"
#include "core/io/reader.h"

// Plays long audio such as music from a buffer that the decoder thread
// keeps filled ahead of the mixer.

// Queues the loading and buffering of a paused stream of the file at path.
// Copies path. The file is opened and decoded on the worker.
RESULT AudioStream_LoadFile(
    const char *path, const AUDIO_PLAY_OPTIONS *options, AUDIO_STREAM **out);

// Loads a paused stream from reader, taking ownership of it on success. The
// reader must own what it reads, and its allocator must stay valid and
// thread-safe until AudioStream_Free returns.
RESULT AudioStream_Load(
    READER *reader, const AUDIO_PLAY_OPTIONS *options, AUDIO_STREAM **out);

// Loads a paused stream of the raw PCM that is the whole of reader, as
// AudioStream_Load does for an encoded file. A size that is not whole
// sample frames is a failure.
RESULT AudioStream_LoadPcm(
    READER *reader, AUDIO_PCM_FORMAT format, const AUDIO_PLAY_OPTIONS *options,
    AUDIO_STREAM **out);

// Returns the load state without waiting. READY means the initial
// buffering is complete.
AUDIO_LOAD_STATE AudioStream_GetState(const AUDIO_STREAM *stream);
RESULT AudioStream_GetResult(const AUDIO_STREAM *stream);
RESULT AudioStream_GetInfo(const AUDIO_STREAM *stream, AUDIO_INFO *out);

// Starts or resumes a ready stream. Reports failure while it is loading.
RESULT AudioStream_Play(AUDIO_STREAM *stream);
void AudioStream_SetPaused(AUDIO_STREAM *stream, bool paused);

// Stops at the current position. Play resumes from that position.
void AudioStream_Stop(AUDIO_STREAM *stream);
bool AudioStream_IsFinished(const AUDIO_STREAM *stream);
RESULT AudioStream_SetVolume(AUDIO_STREAM *stream, float volume);
RESULT AudioStream_SetPan(AUDIO_STREAM *stream, float pan);

// Reports failure for a rate that exceeds the stream's buffering capacity.
RESULT AudioStream_SetPitch(AUDIO_STREAM *stream, float pitch);

// Changes the loop for audio not yet buffered.
RESULT AudioStream_SetLoop(AUDIO_STREAM *stream, AUDIO_LOOP loop);

// Pauses playback and moves to position in the background, setting LOADING
// until ready. Play resumes playback.
RESULT AudioStream_Seek(AUDIO_STREAM *stream, uint64_t position);

// Returns the position of the source in sample frames, not counting
// buffered audio. For display and diagnostics only.
uint64_t AudioStream_GetPosition(const AUDIO_STREAM *stream);

// Changes volume linearly over seconds of active playback.
RESULT AudioStream_Fade(
    AUDIO_STREAM *stream, float volume, double seconds, bool stop_after);

// Stops playback, waits for the reader to be released and frees the
// stream. A decoder failure stops playback and sets FAILED, with its
// failure in AudioStream_GetResult until this call.
void AudioStream_Free(AUDIO_STREAM *stream);

// Decodes ahead for each stream and frees each released one, on the
// decoder thread. Returns whether there was work.
bool AudioStream_Pump(void);

// Adds every stream to out, for the mixer callback with Audio_Lock held.
void AudioStream_MixAll(float *out, uint32_t frames);

// Frees every stream, for Audio_Shutdown after the decoder thread ends.
void AudioStream_FreeAll(void);
