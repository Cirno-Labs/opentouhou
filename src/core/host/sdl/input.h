#pragma once

#include "core/host/sdl/hotkeys.h"
#include "core/ini.h"
#include "core/input.h"

#include <stddef.h>

// Reads the game's input and the host's hotkeys once per display frame,
// and lets a game read presses and devices and change its bindings from a
// tick.

// Creates the input of schema, with the host's hotkeys beside it, and
// loads the bindings of both from ini.
void SdlHost_OpenInput(const INPUT_SCHEMA *schema, const INI *ini);

// Writes the bindings into ini.
void SdlHost_SaveInput(INI *ini);

// Reads the devices for the ticks of a display frame: the tick's input
// with its clock fields, the input of each kind of device, and the presses
// outside the bindings. Returns the hotkeys that went down.
SDL_HOST_HOTKEYS SdlHost_SampleInput(void);

// Returns the input of the ticks of the display frame, schema->players
// input structs, one after another.
const void *SdlHost_GetTickInput(void);

// Ends what a tick sees of the presses, and applies the binding requests
// that it made.
void SdlHost_ApplyInputRequests(void);

// Destroys the input.
void SdlHost_CloseInput(void);

// The functions below let a game read and change the host's input
// bindings from a tick. The reads give values that the SDL host took before
// the ticks of the display frame. The requests are queued and applied
// after the tick, in order, so a tick never sees the host change under
// it. the SDL host saves the results to config.ini with its own settings.

// Returns whether a gamepad or joystick control went down since the tick
// before, and writes that one control into out. the SDL host reads the pads
// once per display frame, and only the first tick after a press sees it.
bool SdlHost_GetPadPress(INPUT_BINDING *out);

// Writes into out the input of the game's schema that one kind of device
// gave, as Input_GetDevice does. the SDL host takes it with the tick's input,
// before the ticks of the display frame, so every tick of a display frame
// sees the same values as its input.
void SdlHost_GetDeviceInput(INPUT_DEVICE device, void *out);

// Returns whether a keyboard control went down since the tick before,
// including keys outside the game's bindings. Writes its chord into out.
// Keeps a pending press across display frames without ticks; only the
// first tick sees it. Ordinary triggers replace pending modifier-only or
// lock-only triggers. Modifier-only presses are included otherwise.
bool SdlHost_GetKeyPress(INPUT_BINDING *out);

// Writes up to capacity bindings of action, of player (0 for player 1) in
// the game's input schema, into out, and returns how many the action has.
size_t SdlHost_GetBindings(
    int32_t player, size_t action, INPUT_BINDING *out, size_t capacity);

// Asks to add binding to action of player in the game's input schema.
void SdlHost_RequestBind(int32_t player, size_t action, INPUT_BINDING binding);

// Asks to remove binding from action of player in the game's input schema.
void SdlHost_RequestUnbind(
    int32_t player, size_t action, INPUT_BINDING binding);

// Asks to set the gamepad and joystick bindings of the game's actions back
// to the defaults. The keyboard bindings stay.
void SdlHost_RequestResetPadBindings(void);
