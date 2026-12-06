#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "pc98/pmd/data.h"
#include "pc98/pmd/types.h"

// Steps PMD's music tracks through their command bytes each tick,
// driving the FM, SSG and rhythm parts.

void MusicSeq_Init(PMD *pmd, const ALLOCATOR *allocator);
RESULT MusicSeq_Load(PMD *pmd, const PMD_SONG *music);
RESULT MusicSeq_Start(PMD *pmd);
void MusicSeq_Stop(PMD *pmd);

void MusicSeq_SetMask(MUSIC_SEQUENCE *sequence, uint8_t part, uint8_t mask);

// Runs SSG parts before FM parts. Drum takeover precedes slur/glide parsing;
// inline effects keep the issuing part's mask until dispatch ends.
RESULT MusicSeq_Step(PMD *pmd);
