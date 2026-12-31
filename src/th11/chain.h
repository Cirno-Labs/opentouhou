#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs the per-frame update and draw callbacks in priority order, lower
// first. A new element runs before the elements already at its priority.

// Tells the update chain what to do after a callback.
typedef enum {
    CHAIN_REMOVE = 0, // removes the element and continues
    CHAIN_CONTINUE = 1, // keeps the element and continues
    CHAIN_AGAIN = 2, // runs the same callback again
    CHAIN_STOP = 3, // stops the run; the frame goes on
    CHAIN_QUIT = 4, // stops the run; the game quits
    CHAIN_RESET = 5, // stops the run; the game starts again
    CHAIN_RESTART = 6, // runs the update chain again from the start
    CHAIN_AUXILIARY = 7, // calls the element's auxiliary and continues
} CHAIN_STATUS;

// Tells the frame loop how a run of the update chain ended.
typedef enum {
    CHAIN_RUN_CONTINUE,
    CHAIN_RUN_QUIT,
    CHAIN_RUN_RESET,
} CHAIN_RUN;

typedef struct CHAIN_ELEM {
    CHAIN_STATUS (*callback)(void *arg);
    // Called once, before the element is linked in. The element is linked
    // in even when it fails, and the add returns the failure.
    RESULT (*added)(void *arg);
    // Called once when the element is removed.
    void (*deleted)(void *arg);
    // Called instead of callback while the update chain is paused, and
    // after a callback that returns CHAIN_AUXILIARY. Draws never call it.
    void (*auxiliary)(void *arg);
    void *arg;
    int16_t priority;
    // Skips the callback but keeps the element in the chain.
    bool disabled;
    struct CHAIN_ELEM *prev;
    struct CHAIN_ELEM *next;
} CHAIN_ELEM;

// Raised after each calc pass, including before a restart; data is nullptr.
#define CHAIN_EVENT_CALC_END "chain/calc_end"

// Empties both chains and unpauses the update chain.
void Chain_Init(void);

// Sets callback and arg, and clears everything else.
void Chain_InitElem(
    CHAIN_ELEM *elem, CHAIN_STATUS (*callback)(void *), void *arg);

// Calls added, then inserts elem by priority, which must be at least 0.
// Returns what added returned.
RESULT Chain_AddCalc(CHAIN_ELEM *elem, int16_t priority);
RESULT Chain_AddDraw(CHAIN_ELEM *elem, int16_t priority);

// Unlinks elem and calls deleted. Does nothing when elem is in no chain.
void Chain_Remove(CHAIN_ELEM *elem);

// Pauses or unpauses the update chain. While paused, it calls auxiliary
// instead of callback.
void Chain_SetPaused(bool paused);

// Runs the update chain. A run in which no callback ran also quits. A
// disabled element counts as having run; one with no callback does not.
CHAIN_RUN Chain_RunCalc(void);

// Runs the draw chain. Pausing does not apply to it, and CHAIN_RESTART
// and CHAIN_AUXILIARY count as CHAIN_CONTINUE.
void Chain_RunDraw(void);

// Runs one paused update pass, then removes every element, those of the
// update chain first.
void Chain_Shutdown(void);
