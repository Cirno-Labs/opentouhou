#pragma once

// Stands in for the SDL host where a game runs without it. A program that
// needs some of it otherwise, such as the replay harness, copies g_NullHost
// and changes those entries.

#include "core/base/result.h"
#include "core/host/table.h"
#include "core/input.h"

// Gives the game its files, no mods, no input, the schema's default
// bindings and the windowed mode, no tick rate, a wall clock at 0 and the
// date 1970-01-01 00:00:00 UTC; mounts no built-in files, adds no fonts and
// ignores every request but binding ones.
extern const HOST g_NullHost;

// Makes get_files hold data_dir, read-only, as mount_data mounts it, and
// get_user_files hold user_dir, writable. Each holds nothing for a nullptr
// directory, as it does before the first call.
RESULT NullHost_OpenFiles(const char *data_dir, const char *user_dir);

// Destroys what NullHost_OpenFiles made.
void NullHost_CloseFiles(void);

// Gives the game's input schema, or nullptr to drop it. get_device_input
// writes zeroed input of its size; get_bindings returns a player's
// bindings, which start at the schema's defaults. Bind, unbind and pad-reset
// requests queue as in the SDL host and take effect at NullHost_EndTick.
void NullHost_SetInputSchema(const INPUT_SCHEMA *schema);

// Applies the queued binding requests; the harness calls it after each tick.
void NullHost_EndTick(void);
