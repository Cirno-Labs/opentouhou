#pragma once

#include "core/base/memory.h"
#include "core/ini.h"
#include "core/input/schema.h"

#include <stddef.h>
#include <stdint.h>

// Holds the bindings of every player of every schema, and turns a reading
// of the devices into each schema's input structs.

typedef struct INPUT_BINDINGS INPUT_BINDINGS;
typedef struct INPUT_DEVICES INPUT_DEVICES;

// Describes one reading of the devices for the bindings.
typedef struct {
    const INPUT_DEVICES *devices;
    // Holds the player that each controller of devices feeds, or -1 for
    // none.
    const int32_t *players;
} INPUT_READING;

// Creates the bindings of schema, with every player's bindings set to the
// defaults. The schema must stay valid while the bindings exist. More than
// INPUT_MAX_ACTIONS actions, a default that does not parse, or a default
// chord with a whole stick in it, is fatal.
//
// Player 1 gets every device's defaults. Player 2, when the schema declares
// two players, gets the gamepad and joystick defaults but no keyboard
// bindings, so that both players can use the keyboard's defaults only by
// rebinding; this keeps one game's two players from fighting over the same
// keys by default.
INPUT_BINDINGS *InputBindings_Create(
    const INPUT_SCHEMA *schema, const ALLOCATOR *allocator);

void InputBindings_Destroy(INPUT_BINDINGS *bindings);

// Adds another schema with its defaults. Chords suppress shorter bindings
// across every schema. Adding the same schema twice, more than
// INPUT_MAX_SCHEMAS schemas, or an action name that another schema has, is
// fatal.
//
// The functions that take a schema accept only the pointers given to
// InputBindings_Create or InputBindings_AddSchema; any other pointer is
// fatal.
void InputBindings_AddSchema(
    INPUT_BINDINGS *bindings, const INPUT_SCHEMA *schema);

// Reads the bindings of every schema from the sections under its prefix:
// [<prefix>.keyboard], [<prefix>.gamepad] and [<prefix>.joystick] for
// player 1, and [<prefix>.p2.keyboard] and so on for player 2. Each value
// is a comma-separated list of binding names. A missing key keeps the
// bindings. An empty value means no bindings. An unknown name, or a chord
// with a whole stick in it, is a warning and is skipped.
void InputBindings_Load(INPUT_BINDINGS *bindings, const INI *ini);

// Writes the bindings of every schema into ini, in the sections that
// InputBindings_Load reads.
void InputBindings_Save(const INPUT_BINDINGS *bindings, INI *ini);

// Evaluates every schema from current, with previous as the reading before
// it, and keeps each player's input struct of every schema. A control that
// works as a button is down from threshold on; a stick reads 0 up to
// deadzone.
void InputBindings_Update(
    INPUT_BINDINGS *bindings, INPUT_READING current, INPUT_READING previous,
    float threshold, float deadzone);

// Writes every player's input struct of schema, from the last
// InputBindings_Update, into out, one after another.
void InputBindings_Read(
    const INPUT_BINDINGS *bindings, const INPUT_SCHEMA *schema, void *out);

// Writes into out every player's input struct of the schema of
// InputBindings_Create that one kind of device gave, as if no other device
// existed: the buttons from the last InputBindings_Update, the sticks from
// reading.
void InputBindings_ReadDevice(
    const INPUT_BINDINGS *bindings, INPUT_READING reading, INPUT_DEVICE device,
    float deadzone, void *out);

// Writes up to capacity bindings of an action of schema into
// out and returns how many the action has.
size_t InputBindings_Get(
    const INPUT_BINDINGS *bindings, const INPUT_SCHEMA *schema, int32_t player,
    size_t action, INPUT_BINDING *out, size_t capacity);

// Adds a binding to an action of schema. A binding already on
// the action does nothing, and so does a binding past the limit of 8
// bindings per device of an action.
void InputBindings_Bind(
    INPUT_BINDINGS *bindings, const INPUT_SCHEMA *schema, int32_t player,
    size_t action, INPUT_BINDING binding);

// Removes a binding from an action of schema. A binding not on
// the action does nothing.
void InputBindings_Unbind(
    INPUT_BINDINGS *bindings, const INPUT_SCHEMA *schema, int32_t player,
    size_t action, INPUT_BINDING binding);

// Sets every action of a player in schema back to the schema's defaults.
void InputBindings_Reset(
    INPUT_BINDINGS *bindings, const INPUT_SCHEMA *schema, int32_t player);
