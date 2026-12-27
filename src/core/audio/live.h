#pragma once

#include "core/audio/types.h"
#include "core/base/result.h"

// Feeds synthesized audio, such as a chip emulator's output, into the
// mixer as a live bus.

typedef struct AUDIO_LIVE AUDIO_LIVE;

// Is the capacity every live input uses: one second at the mixer's rate,
// since a device may take far more than a frame's worth at once.
#define AUDIO_LIVE_CAPACITY_FRAMES 48000

// Creates a live input at the mixer's 48000 Hz stereo rate, with one to
// three distinct groups, a nonzero capacity_frames of buffer and
// prime_frames no larger than it. Copies the groups and reserves fixed
// buffers until AudioLive_Destroy or Audio_Shutdown. Playback starts once
// prime_frames are queued, and waits for them again after an underrun; a
// zero prime plays queued input at once. Follows the main-thread rules of
// device.h.
RESULT AudioLive_Create(
    const AUDIO_GROUP *groups, uint32_t bus_count, uint32_t capacity_frames,
    uint32_t prime_frames, AUDIO_LIVE **out);

// Copies frames of interleaved float stereo for every bus at once. Each
// buffer holds frames * 2 samples and may be reused on return. Zero frames
// succeeds without buffers. Never allocates or waits. Invalid input fails
// before changing queued data.
//
// All buses share one cursor. Overflow drops the oldest frames of every
// bus, and a submission larger than the capacity keeps only its newest
// frames. Group gain and mute apply during mixing, and a paused group is
// silent while the shared timeline advances. Simulation may submit samples
// but must never query playback state.
RESULT AudioLive_Submit(
    AUDIO_LIVE *input, const float *const *buses, uint32_t frames);

// Drops all queued buses together without changing any producer clock, and
// waits for the prime again. Accepts nullptr.
void AudioLive_Clear(AUDIO_LIVE *input);

// Unlinks the input and releases its buffers; the mixer no longer uses it
// on return. Call before Audio_Shutdown.
// Accepts nullptr.
void AudioLive_Destroy(AUDIO_LIVE *input);

// Adds every live input to out, for the mixer callback with Audio_Lock held.
void AudioLive_MixAll(float *out, uint32_t frames);

// Frees every live input, for Audio_Shutdown.
void AudioLive_DestroyAll(void);
