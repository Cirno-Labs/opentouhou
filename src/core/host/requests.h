#pragma once

#include "core/input.h"

#include <stddef.h>
#include <stdint.h>

// Queues the binding changes that a game asks of the SDL host during a tick,
// so that the SDL host applies them only after the tick, and polls the
// presses outside the bindings for core/host/sdl/input.

#define HOST_REQUEST_COUNT 64

typedef enum {
    HOST_REQUEST_BIND,
    HOST_REQUEST_UNBIND,
    HOST_REQUEST_RESET_PAD,
} HOST_REQUEST_TYPE;

typedef struct {
    HOST_REQUEST_TYPE type;
    size_t action;
    INPUT_BINDING binding;
    int32_t player; // the player whose binding changes, 0 for player 1
} HOST_REQUEST;

typedef struct {
    HOST_REQUEST items[HOST_REQUEST_COUNT];
    int32_t count;
} HOST_REQUESTS;

typedef struct {
    bool key_pending;
    bool pad_pending;
    INPUT_BINDING key;
    INPUT_BINDING pad;
} HOST_INPUT_PRESSES;

// Polls unbound keyboard and pad presses before ticks. Keeps the first
// pending press of each kind until a tick consumes the snapshot, preferring
// an ordinary keyboard trigger over a modifier-only or lock-only trigger.
// Leaves out a keyboard chord bound to an action of skipped, such as a
// hotkey.
void HostRequests_PollPresses(
    HOST_INPUT_PRESSES *presses, INPUT_STATE *input,
    const INPUT_SCHEMA *skipped);

// Clears presses after one tick, also when a display frame runs more ticks.
void HostRequests_ClearPresses(HOST_INPUT_PRESSES *presses);

// Returns whether a gamepad control, or else a joystick control, went down
// since the previous call, and writes that one control into out.
bool HostRequests_ReadPadPress(INPUT_STATE *input, INPUT_BINDING *out);

// Queues request. A request past HOST_REQUEST_COUNT in one tick is dropped
// with a warning.
void HostRequests_Queue(HOST_REQUESTS *requests, HOST_REQUEST request);

// Applies the queued bindings to the players they name, in order, and
// empties the queue. The pad reset sets the gamepad and joystick bindings of
// every action back to the defaults and keeps the keyboard bindings.
void HostRequests_ApplyQueuedBindings(
    HOST_REQUESTS *requests, INPUT_STATE *input, const INPUT_SCHEMA *schema);
