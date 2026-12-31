#pragma once

#include "core/host.h"

#include <stddef.h>
#include <stdint.h>

// Stands in for the SDL host in the game tests. Every test that runs game
// code on a host links host_fake.c, whose host is a copy of g_NullHost in
// which the device, clock, window and settings entries read g_FakeHost and
// record their requests in it. FakeHost_Edit makes and selects it on its
// first call, which a constructor here makes before the cases run; a test
// that needs other entries replaces them through FakeHost_Edit from a
// constructor of its own, in whichever order the two run. FakeHost_Reset
// gives the state of the SDL host before its first measurement: no pad
// or key press, no tick rate, no device input, no bindings, no requests
// and the windowed mode.

#define FAKE_HOST_REQUEST_COUNT 32
#define FAKE_HOST_BINDING_COUNT 4
#define FAKE_HOST_PLAYER_COUNT 2
#define FAKE_HOST_DEVICE_INPUT_SIZE 64

// Holds one request. kind is 'b' for a bind, 'u' for an unbind, 'r' for the
// pad reset and 'f' for a window mode, with 1 for fullscreen in action.
// player is the player of a bind or an unbind, 0 for player 1.
typedef struct {
    char kind;
    size_t action;
    INPUT_BINDING binding;
    int32_t player;
} FAKE_HOST_REQUEST;

typedef struct {
    // Holds the control that the next Host_GetPadPress returns once.
    bool pad_pending;
    INPUT_BINDING pad_press;
    // Holds the gamepad buttons that Host_IsPadButtonHeld reports as held
    // for each player, a bit per button code.
    uint32_t gamepad_held[FAKE_HOST_PLAYER_COUNT];
    // Holds the joystick buttons that Host_IsPadButtonHeld reports as held
    // for each player, a bit per button index.
    uint32_t joystick_held[FAKE_HOST_PLAYER_COUNT];
    // Holds the chord that the next Host_GetKeyPress returns once.
    bool key_pending;
    INPUT_BINDING key_press;
    // Holds the tick rate that the next Host_GetTickRate returns once.
    bool tick_rate_measured;
    float tick_rate;
    // Holds what Host_GetDeviceInput writes for each device kind, and its
    // size; a size of 0 means unset.
    uint8_t device_input[INPUT_DEVICE_COUNT][FAKE_HOST_DEVICE_INPUT_SIZE];
    size_t device_input_sizes[INPUT_DEVICE_COUNT];
    // Holds the bindings that Host_GetBindings returns for each player and
    // action.
    INPUT_BINDING bindings[FAKE_HOST_PLAYER_COUNT][INPUT_MAX_ACTIONS]
                          [FAKE_HOST_BINDING_COUNT];
    size_t binding_counts[FAKE_HOST_PLAYER_COUNT][INPUT_MAX_ACTIONS];
    // Holds the window mode that Host_IsFullscreen returns.
    bool fullscreen;
    // Holds the wall clock that Host_GetWallClock returns.
    uint64_t wall_clock;
    size_t save_settings_requests;
    FAKE_HOST_REQUEST requests[FAKE_HOST_REQUEST_COUNT];
    int32_t request_count;
} FAKE_HOST;

extern FAKE_HOST g_FakeHost;

// Returns the host the cases run on, made and selected on the first call.
HOST *FakeHost_Edit(void);

void FakeHost_Reset(void);

// Sets what Host_GetDeviceInput writes for device: size bytes of input,
// the game's input struct. Every device read must be set first.
void FakeHost_SetDeviceInput(
    INPUT_DEVICE device, const void *input, size_t size);
