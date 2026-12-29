#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs the update and draw callbacks in priority order, newest first at an
// equal priority. Owns the lists and the paused update state.

typedef enum {
    CHAIN_REMOVE = 0,
    CHAIN_CONTINUE = 1,
    CHAIN_AGAIN = 2,
    CHAIN_STOP = 3,
    CHAIN_QUIT = 4,
    CHAIN_RESET = 5,
    CHAIN_RESTART = 6,
    CHAIN_AUXILIARY = 7,
} CHAIN_STATUS;

typedef enum {
    CHAIN_RUN_CONTINUE,
    CHAIN_RUN_QUIT,
    CHAIN_RUN_RESET,
} CHAIN_RUN;

typedef struct CHAIN_ELEM {
    CHAIN_STATUS (*callback)(void *arg);

    // Cleared and called before insertion; a failure does not cancel insertion.
    RESULT (*added)(void *arg);

    // Called once after removal.
    void (*deleted)(void *arg);

    // Called by paused updates and CHAIN_AUXILIARY; never by the draw chain.
    void (*auxiliary)(void *arg);
    void *arg;
    int16_t priority;
    bool disabled;
    struct CHAIN_ELEM *prev;
    struct CHAIN_ELEM *next;
} CHAIN_ELEM;

// Raised after each calc pass, including before a restart; data is nullptr.
#define CHAIN_EVENT_CALC_END "chain/calc_end"

// Empties both chains and resumes normal updates.
void Chain_Init(void);

// Sets callback and arg, enables the element and clears its other fields.
void Chain_InitElem(
    CHAIN_ELEM *elem, CHAIN_STATUS (*callback)(void *), void *arg);

// Calls added, then inserts elem by nonnegative priority, even on failure.
RESULT Chain_AddCalc(CHAIN_ELEM *elem, int16_t priority);
RESULT Chain_AddDraw(CHAIN_ELEM *elem, int16_t priority);

// Unlinks elem and calls deleted once. Does nothing when elem is unlinked.
void Chain_Remove(CHAIN_ELEM *elem);

// Selects auxiliary callbacks instead of normal update callbacks while paused.
void Chain_SetPaused(bool paused);

// Runs the update chain. Disabled callbacks count; null callbacks do not.
// An empty run quits. RESTART begins another pass and AGAIN rechecks enabled.
CHAIN_RUN Chain_RunCalc(void);

// Runs the draw chain, ignoring pause, RESTART and AUXILIARY.
void Chain_RunDraw(void);

// Runs one paused update pass, then removes updates and draws in that order.
void Chain_Shutdown(void);
