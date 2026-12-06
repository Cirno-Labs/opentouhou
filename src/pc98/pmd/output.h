#pragma once

// Sends PMD synthesis to the native music group, including chip effects.
// Mixes FM, rhythm and SSG into one filtered stereo stream.

#include "pc98/pmd/driver.h"

typedef struct PMD_OUTPUT PMD_OUTPUT;

// Creates a live mixer input. Requires initialized core audio. Allocates
// producer storage from allocator; Free releases the mixer input only.
RESULT PmdOutput_Create(const ALLOCATOR *allocator, PMD_OUTPUT **out);

// Advances the driver by frames at 48000 Hz and submits stereo samples.
// A null output discards samples while advancing the same driver state.
RESULT PmdOutput_Render(PMD_OUTPUT *output, PMD *pmd, size_t frames);

// Releases the mixer input before Audio_Shutdown and allocator teardown.
// Accepts null.
void PmdOutput_Free(PMD_OUTPUT *output);
