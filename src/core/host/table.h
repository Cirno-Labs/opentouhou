#pragma once

// Declares the HOST table, one entry per ask of a game, and the Host_*
// calls, which go to the table that Host_Use selected.

#include "core/base/result.h"
#include "core/input.h"
#include "core/vfs/types.h"

#include <stddef.h>
#include <stdint.h>

// The rate in ticks per second at which a host runs the game at full speed.
#define HOST_TICK_RATE 60

typedef struct {
    // Returns the game's data files: the data folder, read-only, at
    // priority 0, under the game's archives and the mods.
    VFS *(*get_files)(void);

    // Returns the files that the game keeps, such as scores and replays:
    // the user folder, writable, or an empty VFS that refuses writes when
    // there is no user folder.
    VFS *(*get_user_files)(void);

    // Returns the wall clock in milliseconds, from an unspecified start.
    // A game's simulation and RNG never read it.
    uint64_t (*get_wall_clock)(void);

    // Returns the date and time, in seconds since 1970-01-01 UTC, as time()
    // does. A replay host returns a fixed date that advances with the ticks.
    int64_t (*get_date)(void);

    // Returns whether the host measured the tick rate since the tick
    // before, and writes the rate, in ticks per second, into out. The rate
    // is HOST_TICK_RATE at full speed and falls when the computer cannot
    // keep up.
    bool (*get_tick_rate)(float *out);

    // Writes into out the input of the game's schema that one kind of
    // device gave, as Input_GetDevice does.
    void (*get_device_input)(INPUT_DEVICE device, void *out);

    // Writes up to capacity bindings of action, of player (0 for player 1),
    // into out, and returns how many the action has.
    size_t (*get_bindings)(
        int32_t player, size_t action, INPUT_BINDING *out, size_t capacity);

    // Returns whether a keyboard control went down since the tick before,
    // including keys outside the game's bindings. Writes its chord into out.
    bool (*get_key_press)(INPUT_BINDING *out);

    // Returns whether a gamepad or joystick control went down since the
    // tick before, and writes that one control into out.
    bool (*get_pad_press)(INPUT_BINDING *out);

    // Returns whether a controller of player (0 for player 1) held button
    // when the host sampled the input for the tick. Only a single gamepad
    // or joystick button can read true. An invalid player reads false.
    bool (*is_pad_button_held)(int32_t player, INPUT_BINDING button);

    // Returns whether the window is fullscreen.
    bool (*is_fullscreen)(void);

    // Asks to add binding to action of player (0 for player 1). Requests
    // apply after the tick, in order.
    void (*request_bind)(int32_t player, size_t action, INPUT_BINDING binding);

    // Asks to remove binding from action of player (0 for player 1).
    void (*request_unbind)(
        int32_t player, size_t action, INPUT_BINDING binding);

    // Asks to set the gamepad and joystick bindings back to the defaults.
    void (*request_reset_pad_bindings)(void);

    // Asks for the fullscreen or the windowed mode after the tick.
    void (*request_fullscreen)(bool fullscreen);

    // Asks to save the settings and bindings to config.ini after the tick.
    // Several requests in one tick save once.
    void (*request_save_settings)(void);
} HOST;

// Selects the host that every Host_* call goes to. A program calls it once
// before anything else.
void Host_Use(const HOST *host);

// The calls, each declared as Host_<name>, which calls the entry <field> of
// the selected host with the same arguments.
// clang-format off
#define HOST_VOID_CALLS(X)                                                     \
    X(void, GetDeviceInput, get_device_input,                                  \
      (INPUT_DEVICE device, void *out), (device, out))                         \
    X(void, RequestBind, request_bind,                                         \
      (int32_t player, size_t action, INPUT_BINDING binding),                  \
      (player, action, binding))                                               \
    X(void, RequestUnbind, request_unbind,                                     \
      (int32_t player, size_t action, INPUT_BINDING binding),                  \
      (player, action, binding))                                               \
    X(void, RequestResetPadBindings, request_reset_pad_bindings, (), ())       \
    X(void, RequestFullscreen, request_fullscreen,                             \
      (bool fullscreen), (fullscreen))                                         \
    X(void, RequestSaveSettings, request_save_settings, (), ())

#define HOST_CALLS(X)                                                          \
    X(VFS *, GetFiles, get_files, (), ())                                      \
    X(VFS *, GetUserFiles, get_user_files, (), ())                             \
    X(uint64_t, GetWallClock, get_wall_clock, (), ())                          \
    X(int64_t, GetDate, get_date, (), ())                                      \
    X(bool, GetTickRate, get_tick_rate, (float *out), (out))                   \
    X(size_t, GetBindings, get_bindings,                                       \
      (int32_t player, size_t action, INPUT_BINDING *out, size_t capacity),    \
      (player, action, out, capacity))                                         \
    X(bool, GetKeyPress, get_key_press, (INPUT_BINDING *out), (out))           \
    X(bool, GetPadPress, get_pad_press, (INPUT_BINDING *out), (out))           \
    X(bool, IsPadButtonHeld, is_pad_button_held,                               \
      (int32_t player, INPUT_BINDING button), (player, button))                \
    X(bool, IsFullscreen, is_fullscreen, (), ())
// clang-format on

#define HOST_DECLARE(ret, name, field, params, args) ret Host_##name params;

HOST_VOID_CALLS(HOST_DECLARE)
HOST_CALLS(HOST_DECLARE)
