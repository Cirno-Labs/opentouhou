#pragma once

// Registers replay observations before reference edges and start overrides
// after startup assets load. Normal play leaves both callbacks unset.

#include "th03/session.h"

typedef struct {
    void (*on_vsync)(void *arg);
    void (*on_start)(void *arg, SESSION *session);
    void *arg;
} HOOKS;

void Hooks_Set(HOOKS hooks);
void Hooks_CallOnVSync(void);
void Hooks_CallOnStart(SESSION *session);
