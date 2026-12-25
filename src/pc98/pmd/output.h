#pragma once

// Sends PMD synthesis to the native music group, including chip effects.
// Mixes FM, rhythm and SSG into one filtered stereo stream.

#include "pc98/pmd/driver.h"

typedef struct PMD_OUTPUT PMD_OUTPUT;

// Opens a live mixer input. Core audio must be initialized.
RESULT PmdOutput_Open(const ALLOCATOR *allocator, PMD_OUTPUT **out);

// Renders frames at 48000 Hz into the mixer. A null output discards them.
RESULT PmdOutput_Render(PMD_OUTPUT *output, PMD *pmd, size_t frames);

// Releases the mixer input. Call it before Audio_Shutdown. It accepts
// null.
void PmdOutput_Close(PMD_OUTPUT *output);
