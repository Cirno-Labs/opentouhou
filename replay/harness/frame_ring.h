#pragma once

#include "core/base/result.h"
#include "core/base/types.h"
#include "core/image.h"

// Hands the frames of one run to another that runs the same case at the
// same time, through a file that both map, as a ring of frame slots.

// Example:
// FRAME_RING *ring;
// MUST(FrameRing_Open(path, FRAME_RING_READER, 640, 480, limits, &ring));
// IMAGE theirs;
// uint32_t skipped_calcs;
// bool ended;
// MUST(FrameRing_Receive(ring, &theirs, &skipped_calcs, &ended));
// ... compare theirs with this run's frame ...
// FrameRing_Release(ring);
// FrameRing_Close(ring, true);

typedef enum {
    FRAME_RING_WRITER,
    FRAME_RING_READER,
} FRAME_RING_ROLE;

// Bounds each wait for the other side. Each side waits only for the
// other: the writer while the ring is full, the reader until the next
// frame is there. A side that closes marks itself done or failed, and the
// other then stops instead of waiting; a side that makes no progress for
// start_ms before its first frame, which covers a game's start, or
// stall_ms after it, counts as failed. A side progresses as it hands over
// or frees a frame, and as it runs one (FrameRing_CountFrame), so a run
// that hands over only some of its frames still shows that it runs.
typedef struct {
    uint32_t start_ms;
    uint32_t stall_ms;
} FRAME_RING_LIMITS;

typedef struct FRAME_RING FRAME_RING;

// Maps the file at path, which it creates when it is missing, for frames
// of width x height. Fails when another run mapped it for another size.
RESULT FrameRing_Open(
    const char *path, FRAME_RING_ROLE role, int32_t width, int32_t height,
    FRAME_RING_LIMITS limits, FRAME_RING **out);

// Waits for the slot that the next FrameRing_Publish fills and points out
// at it, so that the writer can put its frame there and publish it without
// a copy. Sets *ended, and leaves out empty, when the reader has closed
// after a completed run.
RESULT FrameRing_Reserve(FRAME_RING *ring, IMAGE *out, bool *ended);

// Copies screen into the next slot once one is free, with the calcs that
// the writer skipped since its last frame, or publishes the slot without
// a copy when screen is the one that FrameRing_Reserve gave. Sets *ended,
// and copies nothing, when the reader has closed after a completed run.
RESULT FrameRing_Publish(
    FRAME_RING *ring, const IMAGE *screen, uint32_t skipped_calcs, bool *ended);

// Waits for the next frame and points out at its slot, whose pixels stay
// valid until FrameRing_Release, and sets *skipped_calcs to the calcs that
// the writer skipped before it. Sets *ended when the writer has closed
// after a completed run and sent every frame.
RESULT FrameRing_Receive(
    FRAME_RING *ring, IMAGE *out, uint32_t *skipped_calcs, bool *ended);

// Frees the slot of the frame that FrameRing_Receive returned.
void FrameRing_Release(FRAME_RING *ring);

// Counts a frame that this side ran, handed over or not.
void FrameRing_CountFrame(FRAME_RING *ring);

// Marks this side done after a completed run, else failed, and unmaps
// the file.
void FrameRing_Close(FRAME_RING *ring, bool completed);
