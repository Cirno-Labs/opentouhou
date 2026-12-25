#pragma once

// Stands in for the SDL host where a game runs without it. A program that
// needs some of it otherwise, such as the replay harness, copies g_NullHost
// and changes those entries.

#include "core/base/result.h"
#include "core/host/table.h"
#include "core/input.h"

// Gives the game its files and the schema's default bindings, and nothing
// else: no input, no mods, a clock at 0 and the date 1970-01-01. Ignores
// every request but binding ones.
extern const HOST g_NullHost;

// Makes get_files hold data_dir, read-only, as mount_data mounts it, and
// get_user_files hold user_dir, writable. Each holds nothing for a nullptr
// directory, as it does before the first call.
RESULT NullHost_OpenFiles(const char *data_dir, const char *user_dir);

// Destroys what NullHost_OpenFiles made.
void NullHost_CloseFiles(void);

// Gives the game's input schema, or nullptr to drop it. Input stays zeroed,
// and binding requests take effect at NullHost_EndTick.
void NullHost_SetInputSchema(const INPUT_SCHEMA *schema);

// Applies the queued binding requests; the harness calls it after each tick.
void NullHost_EndTick(void);
