#pragma once

// The replay harness's hooks into the game: each registered hook runs
// before a reference VSync, after shot selection, or when a boss resets
// its damage.

#include "th02/session.h"

#include "core/base/types.h"

typedef struct {
    // Runs before each reference VSync.
    void (*on_vsync)(void *arg);
    // Sets the start values after shot selection, before MAIN or MAINE.
    void (*on_start)(void *arg, SESSION *session);
    // Runs on each boss damage reset; threshold is the smallest damage that
    // defeats the boss or advances its phase.
    void (*on_boss)(void *arg, int16_t *damage, int16_t threshold);
    void *arg;
} HOOKS;

// Replaces the registered hooks wholesale.
void Hooks_Set(HOOKS hooks);

// Calls on_vsync, if registered.
void Hooks_CallOnVSync(void);

// Calls on_start with session, if registered.
void Hooks_CallOnStart(SESSION *session);

// Calls on_boss with damage and threshold, if registered.
void Hooks_CallOnBoss(int16_t *damage, int16_t threshold);
