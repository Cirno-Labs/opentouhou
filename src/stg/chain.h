#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs the games' per-frame update and draw callbacks in priority order,
// letting elements add, remove or reorder themselves mid-run.

// Tells the update chain what to do after a callback.

typedef enum {
    CHAIN_REMOVE = 0, // removes the element and continues
    CHAIN_CONTINUE = 1, // keeps the element and continues
    CHAIN_AGAIN = 2, // runs the same callback again
    CHAIN_STOP = 3, // stops the run; the frame goes on
    CHAIN_QUIT = 4, // stops the run; the game quits
    CHAIN_RESET = 5, // stops the run; the game starts again
    CHAIN_RESTART = 6, // runs the update chain again from the start
} CHAIN_STATUS;

// Tells the frame loop how a run of the update chain ended.
typedef enum {
    CHAIN_RUN_CONTINUE,
    CHAIN_RUN_QUIT,
    CHAIN_RUN_RESET,
} CHAIN_RUN;

typedef struct CHAIN_ELEM {
    CHAIN_STATUS (*callback)(void *arg);
    // Called when the element is added. A failure is returned by the add.
    RESULT (*added)(void *arg);
    // Called once when the element is removed.
    void (*deleted)(void *arg);
    void *arg;
    int16_t priority;
    struct CHAIN_ELEM *prev;
    struct CHAIN_ELEM *next;
} CHAIN_ELEM;

// Raised after each calc pass, including before a restart; data is nullptr.
#define CHAIN_EVENT_CALC_END "chain/calc_end"

// The game has one update chain and one draw chain. Each lists elements
// by priority, lower first; by default, an element added at an existing
// priority runs after the elements already there.

// Picks how the chains order their elements. The zero value is the
// default order.
typedef struct {
    // Adds an element ahead of the elements already at its priority.
    bool add_ahead;
    // Calls added before the element is linked in.
    bool added_first;
    // Reads the element that follows the running one before its callback
    // runs: an element that the callback adds right after the running one
    // waits for the next run, and the run goes on past a running element
    // that removes itself.
    bool next_first;
} CHAIN_ORDER;

// Empties both chains and restores the default order.
void Chain_Init(void);

// Sets the order of both chains until the next Chain_Init.
void Chain_SetOrder(const CHAIN_ORDER *order);

// Sets callback and arg and clears everything else.
void Chain_InitElem(
    CHAIN_ELEM *elem, CHAIN_STATUS (*callback)(void *), void *arg);

// Inserts elem by priority, which must be at least 0, then calls added.
RESULT Chain_AddCalc(CHAIN_ELEM *elem, int16_t priority);
RESULT Chain_AddDraw(CHAIN_ELEM *elem, int16_t priority);

// Unlinks elem and calls deleted. Does nothing when elem is in no chain.
void Chain_Remove(CHAIN_ELEM *elem);

// Runs the update chain. A run in which no callback ran also quits.
CHAIN_RUN Chain_RunCalc(void);

// Runs the draw chain. CHAIN_RESTART counts as CHAIN_CONTINUE there.
void Chain_RunDraw(void);

// Removes every element: the update chain's first, in order.
void Chain_Shutdown(void);
