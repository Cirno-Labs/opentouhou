#pragma once

#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

typedef struct CONGRATULATIONS_DATA CONGRATULATIONS_DATA;

typedef struct {
    const CONGRATULATIONS_DATA *data;
} CONGRATULATIONS_ASSETS;

// Preloads both characters' five rank pictures. Leaves out empty and
// releases partial allocations on failure.
RESULT Congratulations_Load(
    VFS *files, const ALLOCATOR *allocator, CONGRATULATIONS_ASSETS *out);
void Congratulations_Free(
    CONGRATULATIONS_ASSETS *assets, const ALLOCATOR *allocator);

// Borrows assets, MAINE Session, clock and input until End. Preserves
// inherited text RAM and font state. The parent owns Extra's entry tone.
void Congratulations_Begin(
    const CONGRATULATIONS_ASSETS *assets, const SESSION *session,
    WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains the picture, fade and paired release/press wait. Returns sticky
// completion after the final blackout. Services no device clock.
bool Congratulations_Update(const INPUT_SAMPLE *sample);
void Congratulations_End(void);
