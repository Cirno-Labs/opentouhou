#pragma once

#include "replay/recorder/session.h"

#include <stddef.h>
#include <stdint.h>

// Leads a game's generator to a replay's seed for `rpy`, by restarts that
// forks of the game measure ahead.

// Gives the draws of the game's generator (RECORDER_REPLAY_HOOKS) from
// seed a to seed b.
int32_t RecorderSteer_GetDistance(
    const RECORDER_SESSION *s, uint16_t a, uint16_t b);

// Runs probe(arg, result) in a fork of the game and copies the size bytes
// that it wrote to result back. Returns false, with result as it was,
// without fork. The game in this process does not move.
bool RecorderSteer_Probe(
    void (*probe)(void *arg, void *result), void *arg, void *result,
    size_t size);

// Leads from the first stage of a run to the same stage on seed target, by
// restarts timed in forks of the game.
RESULT RecorderSteer_ToSeed(RECORDER_SESSION *s, uint16_t target);
