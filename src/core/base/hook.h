#pragma once

// Runs callbacks on named events. The module that raises an event publishes
// its name as a macro beside its API, with what data points to; a subscriber
// passes that name. The registry has fixed sizes and allocates nothing.

#include "core/base/result.h"

typedef void (*HOOK_FN)(void *arg, void *data);

// Adds fn to the named event; fails when the registry or the event is full.
// event must outlive the subscription.
RESULT Hook_Subscribe(const char *event, HOOK_FN fn, void *arg);

// Removes the subscription of fn with arg; no-op without one.
void Hook_Unsubscribe(const char *event, HOOK_FN fn, void *arg);

// Calls the event's subscribers in subscription order; no-op without any.
void Hook_Call(const char *event, void *data);

// Drops every subscription (tests, program exit).
void Hook_Clear(void);
