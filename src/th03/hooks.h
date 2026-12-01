#pragma once

// Holds the replay callbacks: one observes the game before each emulated
// VSync, the other overrides the start state after startup assets load.
// Normal play leaves both unset.

#include "th03/session.h"

typedef struct {
    void (*on_vsync)(void *arg);
    void (*on_start)(void *arg, SESSION *session);
    void *arg;
} HOOKS;

void Hooks_Set(HOOKS hooks);
void Hooks_CallOnVSync(void);
void Hooks_CallOnStart(SESSION *session);
