#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "pc98/pmd/data.h"
#include "pc98/pmd/types.h"

// Steps PMD's music tracks through their command bytes each tick,
// driving the FM, SSG and rhythm parts.

void PmdSequence_Create(PMD *pmd, const ALLOCATOR *allocator);
RESULT PmdSequence_Load(PMD *pmd, const PMD_SONG *music);
RESULT PmdSequence_Start(PMD *pmd);
void PmdSequence_Stop(PMD *pmd);

void PmdSequence_SetMask(MUSIC_SEQUENCE *sequence, uint8_t part, uint8_t mask);

// Runs SSG parts before FM parts. Drum takeover precedes slur/glide parsing;
// inline effects keep the issuing part's mask until dispatch ends.
RESULT PmdSequence_Step(PMD *pmd);
