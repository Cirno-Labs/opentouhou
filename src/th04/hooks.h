#pragma once

// Observes each physical edge before the logical VSync counters advance.

typedef struct {
    void (*on_vsync)(void *arg);
    void *arg;
} HOOKS;

void Hooks_Set(HOOKS hooks);
void Hooks_CallOnVSync(void);
