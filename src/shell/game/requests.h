#pragma once

#include "core/input.h"

#include <stdint.h>

// The functions below let a game read and change the shell's input
// bindings and window mode from a tick. The reads
// give values that shell/game took before the ticks of the display frame.
// The requests are queued and applied after the tick, in order, so a tick
// never sees the shell change under it. shell/game saves the results to
// config.ini with its own settings.

// Returns whether a gamepad or joystick control went down since the tick
// before, and writes that one control into out. shell/game reads the pads
// once per display frame, and only the first tick after a press sees it.
bool Shell_GetPadPress(INPUT_BINDING *out);

// Writes into out the input of the game's schema that one kind of device
// gave, as Input_GetDevice does. shell/game takes it with the tick's input,
// before the ticks of the display frame, so every tick of a display frame
// sees the same values as its input.
void Shell_GetDeviceInput(INPUT_DEVICE device, void *out);

// Returns whether a keyboard control went down since the tick before,
// including keys outside the game's bindings. Writes its chord into out.
// Keeps a pending press across display frames without ticks; only the
// first tick sees it. Ordinary triggers replace pending modifier-only or
// lock-only triggers. Modifier-only presses are included otherwise.
bool Shell_GetKeyPress(INPUT_BINDING *out);

// Writes up to capacity bindings of action, of player 1 in the game's input
// schema, into out, and returns how many the action has.
size_t Shell_GetBindings(size_t action, INPUT_BINDING *out, size_t capacity);

// Asks to add binding to action of player 1 in the game's input schema.
void Shell_RequestBind(size_t action, INPUT_BINDING binding);

// Asks to remove binding from action of player 1 in the game's input
// schema.
void Shell_RequestUnbind(size_t action, INPUT_BINDING binding);

// Asks to set the gamepad and joystick bindings of the game's actions back
// to the defaults. The keyboard bindings stay.
void Shell_RequestResetPadBindings(void);

// Returns whether the window is fullscreen.
bool Shell_IsFullscreen(void);

// Asks for the fullscreen or the windowed mode, as the fullscreen hotkey
// toggles it.
void Shell_RequestFullscreen(bool fullscreen);

// Asks to save current game settings, shell settings and input bindings to
// config.ini after the tick. Merges edits made on disk while the game ran.
// Multiple requests in one tick save once. Reports errors through the log.
void Shell_RequestSaveSettings(void);
