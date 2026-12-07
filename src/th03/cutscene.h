#pragma once

// Plays predecoded dialogue and ending commands through native display owners.
// Reuses loaded assets and resumes waits on the wait clock.

#include "th03/assets/loaders/cutscene.h"
#include "th03/input.h"
#include "th03/wait.h"

typedef struct {
    bool sensed;
    bool complete;
} CUTSCENE_EVENTS;

void Cutscene_Begin(const CUTSCENE_SCRIPT *script);
CUTSCENE_EVENTS Cutscene_Update(const INPUT_FRAME *input);
