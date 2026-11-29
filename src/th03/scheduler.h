#pragma once

// Resumes the original battle loop across physical-refresh waits. Services
// run in original order; presenting a completed draw never runs them twice.

#include "core/base/types.h"

typedef enum {
    SCHEDULER_RUNNING,
    SCHEDULER_QUIT,
    SCHEDULER_NEXT_ROUND,
    SCHEDULER_END_MATCH,
} SCHEDULER_RESULT;

typedef enum {
    SCHEDULER_UPDATE,
    SCHEDULER_AFTER_PAUSE,
    SCHEDULER_FLASH,
    SCHEDULER_PRESENT,
} SCHEDULER_STEP;

typedef struct {
    SCHEDULER_STEP step;
    SCHEDULER_RESULT result;
    uint32_t frame;
    uint16_t result_frame;
    uint16_t vsync_count;
    uint64_t refreshes;
    uint64_t draws;
    uint8_t reset_frames;
    bool render_timing;
    bool page_back;
    bool paused;
    bool quit_requested;
} SCHEDULER;

typedef struct {
    void (*update)(void *context);
    void (*begin_pause)(void *context);
    bool (*pause_refresh)(void *context);
    bool (*begin_warning)(void *context);
    bool (*warning_refresh)(void *context);
    void (*warnings)(void *context);
    void (*background)(void *context);
    SCHEDULER_RESULT (*draw)(void *context);
    void (*present)(void *context, uint8_t page);
    void (*advance)(void *context);
    void *context;
} SCHEDULER_SERVICES;

void Scheduler_Init(SCHEDULER *scheduler);

// Delivers one physical refresh. cancel suspends after the update or
// during a warning flash; a quit requested in pause finishes that iteration.
SCHEDULER_RESULT Scheduler_Refresh(
    SCHEDULER *scheduler, const SCHEDULER_SERVICES *services, bool cancel);
