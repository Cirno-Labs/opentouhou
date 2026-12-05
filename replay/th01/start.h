#pragma once

#include "replay/harness/game.h"
#include "th01/session.h"

#include <stddef.h>
#include <stdint.h>

// Applies a th01 case's start values (fields.h) to the native game, as the
// dosbox port does in the resident block that REIIDEN reads.

// Writes the start values other than boss_hp and stage_time into the session
// that a Start has set up and announces, before gameplay begins.
void Th01Start_Apply(const START_VALUE *starts, size_t count, SESSION *session);

// Writes the start value boss_hp, if any, over the HP that a boss's setup
// has set.
void Th01Start_ApplyBoss(const START_VALUE *starts, size_t count, int16_t *hp);

// Writes the start value stage_time, if any, over the time that a stage's
// timer has started with.
void Th01Start_ApplyStageTime(
    const START_VALUE *starts, size_t count, uint16_t *time);
