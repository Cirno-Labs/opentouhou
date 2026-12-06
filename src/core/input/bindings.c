#include "core/input/bindings.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/string.h"
#include "core/input/backend.h"
#include "core/input/names.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define INPUT_MAX_BINDINGS_PER_DEVICE 8
#define INPUT_MAX_BINDINGS_PER_ACTION                                          \
    (INPUT_MAX_BINDINGS_PER_DEVICE * INPUT_DEVICE_COUNT)
#define INPUT_STICK_STEP (1.0f / 32767.0f)

typedef struct {
    INPUT_BINDING bindings[INPUT_MAX_BINDINGS_PER_ACTION];
    // Holds whether each chord has started and none of its controls has been
    // released since.
    bool latched[INPUT_MAX_BINDINGS_PER_ACTION];
    // Holds whether each binding is held in the last InputBindings_Update,
    // after suppression by chords.
    bool held[INPUT_MAX_BINDINGS_PER_ACTION];
    size_t count;
} ACTION_BINDINGS;

typedef struct {
    const INPUT_SCHEMA *schema;
    // [player][action], flattened as player * schema->count + action.
    ACTION_BINDINGS *bindings;
    // Holds every player's input struct from the last InputBindings_Update.
    void *output;
} INPUT_SET;

struct INPUT_BINDINGS {
    const ALLOCATOR *allocator;
    // Holds the schema of InputBindings_Create first, then those of
    // InputBindings_AddSchema.
    INPUT_SET sets[INPUT_MAX_SCHEMAS];
    size_t set_count;
};

static const char *const m_DeviceSections[INPUT_DEVICE_COUNT] = {
    [INPUT_DEVICE_KEYBOARD] = "keyboard",
    [INPUT_DEVICE_GAMEPAD] = "gamepad",
    [INPUT_DEVICE_JOYSTICK] = "joystick",
};

static ACTION_BINDINGS *M_Bindings(
    const INPUT_SET *const set, const int32_t player, const size_t action)
{
    return &set->bindings[(size_t)player * set->schema->count + action];
}

static size_t M_BindingsSize(const INPUT_SCHEMA *const schema)
{
    return Mem_ArrSize(
        (size_t)schema->players * schema->count, sizeof(ACTION_BINDINGS));
}

static size_t M_OutputSize(const INPUT_SCHEMA *const schema)
{
    return Mem_ArrSize((size_t)schema->players, schema->size);
}

static INPUT_SET *M_FindSet(
    const INPUT_BINDINGS *const bindings, const INPUT_SCHEMA *const schema)
{
    for (size_t i = 0; i < bindings->set_count; i++) {
        if (bindings->sets[i].schema == schema) {
            return (INPUT_SET *)&bindings->sets[i];
        }
    }
    LOG_FATAL("input: the schema was not given to the bindings");
}

static void *M_FieldAt(void *const out, const size_t offset)
{
    return (uint8_t *)out + offset;
}

static bool M_IsWholeStick(const INPUT_DEVICE device, const uint16_t code)
{
    switch (device) {
    case INPUT_DEVICE_GAMEPAD:
        return code == GAMEPAD_LEFT_STICK || code == GAMEPAD_RIGHT_STICK;
    case INPUT_DEVICE_JOYSTICK:
        return (code & JOY_TAG_MASK) == JOY_TAG_AXIS;
    default:
        return false;
    }
}

static bool M_ChordHasWholeStick(const INPUT_BINDING binding)
{
    if (binding.count < 2) {
        return false;
    }
    for (size_t i = 0; i < binding.count; i++) {
        if (M_IsWholeStick(binding.device, binding.codes[i])) {
            return true;
        }
    }
    return false;
}

static bool M_BindingEqual(const INPUT_BINDING a, const INPUT_BINDING b)
{
    if (a.device != b.device || a.count != b.count) {
        return false;
    }
    for (size_t i = 0; i < a.count; i++) {
        if (a.codes[i] != b.codes[i]) {
            return false;
        }
    }
    return true;
}

static void M_ClearHeld(ACTION_BINDINGS *const bindings)
{
    memset(bindings->latched, 0, sizeof(bindings->latched));
    memset(bindings->held, 0, sizeof(bindings->held));
}

// Parses a comma-separated list of binding names. A name that does not
// parse, or a chord with a whole stick in it, is fatal in the schema's
// defaults and a warning in the INI file.
static void M_ParseBindingList(
    const char *const text, INPUT_DEVICE device, const bool is_default,
    ACTION_BINDINGS *const out)
{
    *out = (ACTION_BINDINGS) {};
    if (text == nullptr) {
        return;
    }
    const char *p = text;
    while (*p != '\0') {
        while (*p == ' ' || *p == '\t' || *p == ',') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        const char *start = p;
        while (*p != '\0' && *p != ',') {
            p++;
        }
        const char *end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
            end--;
        }
        char name[INPUT_BINDING_NAME_SIZE];
        const size_t length = MIN((size_t)(end - start), sizeof(name) - 1);
        memcpy(name, start, length);
        name[length] = '\0';
        if (name[0] == '\0') {
            continue;
        }
        INPUT_BINDING binding;
        const char *problem = nullptr;
        if (!Input_BindingFromName(name, &binding)
            || binding.device != device) {
            problem = "unknown binding";
        } else if (M_ChordHasWholeStick(binding)) {
            problem = "a chord with a whole stick";
        }
        if (problem == nullptr && out->count >= INPUT_MAX_BINDINGS_PER_DEVICE) {
            problem = "past the limit of bindings per device";
        }
        if (problem != nullptr && is_default) {
            LOG_FATAL("input: default \"%s\" is %s", name, problem);
        }
        if (problem != nullptr) {
            LOG_WARNING("input: \"%s\" is %s, skipped", name, problem);
        } else {
            out->bindings[out->count++] = binding;
        }
    }
}

static void M_SetDefaultsFor(
    INPUT_SET *const set, const int32_t player, const bool with_keyboard)
{
    for (size_t i = 0; i < set->schema->count; i++) {
        const INPUT_ACTION *const action = &set->schema->actions[i];
        for (INPUT_DEVICE device = 0; device < INPUT_DEVICE_COUNT; device++) {
            if (device == INPUT_DEVICE_KEYBOARD && !with_keyboard) {
                *M_Bindings(set, player, i) = (ACTION_BINDINGS) {};
                continue;
            }
            ACTION_BINDINGS parsed;
            M_ParseBindingList(action->defaults[device], device, true, &parsed);
            if (device == INPUT_DEVICE_KEYBOARD) {
                *M_Bindings(set, player, i) = parsed;
            } else {
                ACTION_BINDINGS *const bindings = M_Bindings(set, player, i);
                for (size_t j = 0; j < parsed.count
                     && bindings->count < INPUT_MAX_BINDINGS_PER_ACTION;
                     j++) {
                    bindings->bindings[bindings->count++] = parsed.bindings[j];
                }
            }
        }
    }
}

void InputBindings_AddSchema(
    INPUT_BINDINGS *const bindings, const INPUT_SCHEMA *const schema)
{
    ASSERT(schema->count <= INPUT_MAX_ACTIONS);
    ASSERT(schema->players >= 1 && schema->players <= INPUT_MAX_PLAYERS);
    ASSERT(bindings->set_count < INPUT_MAX_SCHEMAS);
    for (size_t i = 0; i < bindings->set_count; i++) {
        const INPUT_SCHEMA *const other = bindings->sets[i].schema;
        ASSERT(other != schema);
        for (size_t a = 0; a < schema->count; a++) {
            for (size_t b = 0; b < other->count; b++) {
                if (strcmp(schema->actions[a].name, other->actions[b].name)
                    == 0) {
                    LOG_FATAL(
                        "input: action \"%s\" is in two schemas",
                        schema->actions[a].name);
                }
            }
        }
    }
    const ALLOCATOR *const allocator = bindings->allocator;
    INPUT_SET *const set = &bindings->sets[bindings->set_count++];
    set->schema = schema;
    set->bindings = Allocator_AllocZ(allocator, M_BindingsSize(schema));
    set->output = Allocator_AllocZ(allocator, M_OutputSize(schema));
    M_SetDefaultsFor(set, 0, true);
    if (schema->players == 2) {
        M_SetDefaultsFor(set, 1, false);
    }
}

INPUT_BINDINGS *InputBindings_Create(
    const INPUT_SCHEMA *const schema, const ALLOCATOR *const allocator)
{
    INPUT_BINDINGS *const bindings =
        Allocator_AllocZ(allocator, sizeof(INPUT_BINDINGS));
    bindings->allocator = allocator;
    InputBindings_AddSchema(bindings, schema);
    return bindings;
}

void InputBindings_Destroy(INPUT_BINDINGS *const bindings)
{
    if (bindings == nullptr) {
        return;
    }
    const ALLOCATOR *const allocator = bindings->allocator;
    for (size_t i = 0; i < bindings->set_count; i++) {
        const INPUT_SET *const set = &bindings->sets[i];
        Allocator_Free(allocator, set->bindings, M_BindingsSize(set->schema));
        Allocator_Free(allocator, set->output, M_OutputSize(set->schema));
    }
    Allocator_Free(allocator, bindings, sizeof(INPUT_BINDINGS));
}

void InputBindings_Read(
    const INPUT_BINDINGS *const bindings, const INPUT_SCHEMA *const schema,
    void *const out)
{
    const INPUT_SET *const set = M_FindSet(bindings, schema);
    memcpy(out, set->output, M_OutputSize(schema));
}

static void M_PlayerSection(
    const INPUT_SCHEMA *const schema, const int32_t player,
    const INPUT_DEVICE device, char *const out, const size_t size)
{
    if (player == 0) {
        snprintf(out, size, "%s.%s", "input", m_DeviceSections[device]);
    } else {
        snprintf(
            out, size, "%s.p%d.%s", "input", player + 1,
            m_DeviceSections[device]);
    }
}

static void M_LoadPlayerDevice(
    INPUT_SET *const set, const INI *const ini, const int32_t player,
    const INPUT_DEVICE device)
{
    char section[128];
    M_PlayerSection(set->schema, player, device, section, sizeof(section));
    for (size_t i = 0; i < set->schema->count; i++) {
        const char *const text =
            Ini_Get(ini, section, set->schema->actions[i].name);
        if (text == nullptr) {
            continue;
        }
        ACTION_BINDINGS *const bindings = M_Bindings(set, player, i);
        ACTION_BINDINGS parsed;
        M_ParseBindingList(text, device, false, &parsed);
        M_ClearHeld(bindings);
        size_t write = 0;
        for (size_t j = 0; j < bindings->count; j++) {
            if (bindings->bindings[j].device != device) {
                bindings->bindings[write++] = bindings->bindings[j];
            }
        }
        bindings->count = write;
        for (size_t j = 0; j < parsed.count
             && bindings->count < INPUT_MAX_BINDINGS_PER_ACTION;
             j++) {
            bindings->bindings[bindings->count++] = parsed.bindings[j];
        }
    }
}

void InputBindings_Load(INPUT_BINDINGS *const bindings, const INI *const ini)
{
    for (size_t i = 0; i < bindings->set_count; i++) {
        INPUT_SET *const set = &bindings->sets[i];
        for (int32_t player = 0; player < set->schema->players; player++) {
            for (INPUT_DEVICE device = 0; device < INPUT_DEVICE_COUNT;
                 device++) {
                M_LoadPlayerDevice(set, ini, player, device);
            }
        }
    }
}

static void M_SaveBindingList(
    INI *const ini, const char *const section, const char *const key,
    const ACTION_BINDINGS *const bindings, const INPUT_DEVICE device)
{
    char text[512] = "";
    size_t length = 0;
    for (size_t i = 0; i < bindings->count; i++) {
        if (bindings->bindings[i].device != device) {
            continue;
        }
        char name[INPUT_BINDING_NAME_SIZE];
        Input_BindingName(bindings->bindings[i], name);
        const size_t name_length = strlen(name);
        if (length + name_length + 2 >= sizeof(text)) {
            continue;
        }
        if (length > 0) {
            text[length++] = ',';
            text[length++] = ' ';
        }
        memcpy(text + length, name, name_length);
        length += name_length;
        text[length] = '\0';
    }
    Ini_Set(ini, section, key, text);
}

static void M_SavePlayerDevice(
    const INPUT_SET *const set, INI *const ini, const int32_t player,
    const INPUT_DEVICE device)
{
    char section[128];
    M_PlayerSection(set->schema, player, device, section, sizeof(section));
    for (size_t i = 0; i < set->schema->count; i++) {
        M_SaveBindingList(
            ini, section, set->schema->actions[i].name,
            M_Bindings(set, player, i), device);
    }
}

void InputBindings_Save(const INPUT_BINDINGS *const bindings, INI *const ini)
{
    for (size_t i = 0; i < bindings->set_count; i++) {
        const INPUT_SET *const set = &bindings->sets[i];
        for (int32_t player = 0; player < set->schema->players; player++) {
            for (INPUT_DEVICE device = 0; device < INPUT_DEVICE_COUNT;
                 device++) {
                M_SavePlayerDevice(set, ini, player, device);
            }
        }
    }
}

static bool M_GamepadButtonBit(
    const INPUT_CONTROLLER_STATE *const controller, const int bit)
{
    return (controller->buttons[bit / 8] & (1u << (bit % 8))) != 0;
}

static bool M_GamepadCodeDown(
    const INPUT_CONTROLLER_STATE *const controller, const uint16_t code,
    const float threshold)
{
    if (code <= GAMEPAD_DPAD_RIGHT) {
        return M_GamepadButtonBit(controller, code);
    }
    switch (code) {
    case GAMEPAD_LEFT_TRIGGER:
        return controller->axes[GAMEPAD_AXIS_LEFT_TRIGGER] >= threshold;
    case GAMEPAD_RIGHT_TRIGGER:
        return controller->axes[GAMEPAD_AXIS_RIGHT_TRIGGER] >= threshold;
    case GAMEPAD_LEFT_STICK_UP:
        return controller->axes[GAMEPAD_AXIS_LEFT_STICK_Y] <= -threshold;
    case GAMEPAD_LEFT_STICK_DOWN:
        return controller->axes[GAMEPAD_AXIS_LEFT_STICK_Y] >= threshold;
    case GAMEPAD_LEFT_STICK_LEFT:
        return controller->axes[GAMEPAD_AXIS_LEFT_STICK_X] <= -threshold;
    case GAMEPAD_LEFT_STICK_RIGHT:
        return controller->axes[GAMEPAD_AXIS_LEFT_STICK_X] >= threshold;
    case GAMEPAD_RIGHT_STICK_UP:
        return controller->axes[GAMEPAD_AXIS_RIGHT_STICK_Y] <= -threshold;
    case GAMEPAD_RIGHT_STICK_DOWN:
        return controller->axes[GAMEPAD_AXIS_RIGHT_STICK_Y] >= threshold;
    case GAMEPAD_RIGHT_STICK_LEFT:
        return controller->axes[GAMEPAD_AXIS_RIGHT_STICK_X] <= -threshold;
    case GAMEPAD_RIGHT_STICK_RIGHT:
        return controller->axes[GAMEPAD_AXIS_RIGHT_STICK_X] >= threshold;
    default:
        return false;
    }
}

static bool M_JoystickCodeDown(
    const INPUT_CONTROLLER_STATE *const controller, const uint16_t code,
    const float threshold)
{
    const uint16_t tag = code & JOY_TAG_MASK;
    const uint16_t index = code & JOY_INDEX_MASK;
    switch (tag) {
    case JOY_TAG_BUTTON:
        return M_GamepadButtonBit(controller, index);
    case JOY_TAG_HAT_DIR: {
        const int hat = index / 4;
        const int dir = index % 4;
        if (hat >= 4) {
            return false;
        }
        return (controller->hats[hat] & (1u << Input_GetHatBit(dir))) != 0;
    }
    case JOY_TAG_AXIS_DIR: {
        const int axis = index / 2;
        const int dir = index % 2;
        if (axis >= 8) {
            return false;
        }
        return dir == JOY_AXIS_DIR_POSITIVE
            ? controller->axes[axis] >= threshold
            : controller->axes[axis] <= -threshold;
    }
    default:
        return false;
    }
}

static bool M_ControlDown(
    const INPUT_READING reading, const INPUT_DEVICE device, const uint16_t code,
    const int32_t player, const float threshold)
{
    const INPUT_DEVICES *const devices = reading.devices;
    if (device == INPUT_DEVICE_KEYBOARD) {
        return Input_IsKeyDown(devices->keys, code);
    }
    for (size_t i = 0; i < devices->controller_count; i++) {
        const INPUT_CONTROLLER_STATE *const state = &devices->controllers[i];
        if (state->device != device || reading.players[i] != player) {
            continue;
        }
        const bool down = device == INPUT_DEVICE_GAMEPAD
            ? M_GamepadCodeDown(state, code, threshold)
            : M_JoystickCodeDown(state, code, threshold);
        if (down) {
            return true;
        }
    }
    return false;
}

static bool M_ChordDown(
    const INPUT_READING current, const INPUT_READING previous,
    const INPUT_BINDING binding, const bool latched, const int32_t player,
    const float threshold)
{
    for (size_t i = 0; i < binding.count; i++) {
        const uint16_t code = binding.codes[i];
        if (!M_ControlDown(current, binding.device, code, player, threshold)) {
            return false;
        }
    }
    if (binding.count == 1 || latched) {
        return true;
    }
    const uint16_t trigger = binding.codes[binding.count - 1];
    return !M_ControlDown(previous, binding.device, trigger, player, threshold);
}

// Returns whether a control of a binding stands for a control of a chord:
// the same code, or a generic keyboard modifier and its left or right key.
static bool M_ControlMatches(
    const INPUT_DEVICE device, const uint16_t a, const uint16_t b)
{
    if (a == b) {
        return true;
    }
    if (device != INPUT_DEVICE_KEYBOARD) {
        return false;
    }
    const bool a_generic = a >= KEY_GENERIC_MODIFIERS;
    const bool b_generic = b >= KEY_GENERIC_MODIFIERS;
    if (a_generic == b_generic) {
        return false;
    }
    const uint16_t specific = a_generic ? b : a;
    return Input_IsModifierKey(specific)
        && Input_GetModifierIndex(a) == Input_GetModifierIndex(b);
}

static bool M_InChord(const INPUT_BINDING binding, const INPUT_BINDING chord)
{
    if (binding.device != chord.device || binding.count >= chord.count) {
        return false;
    }
    for (size_t i = 0; i < binding.count; i++) {
        bool found = false;
        for (size_t j = 0; j < chord.count && !found; j++) {
            found = M_ControlMatches(
                binding.device, binding.codes[i], chord.codes[j]);
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

static bool M_IsButton(const INPUT_SET *const set, const size_t action)
{
    return set->schema->actions[action].type == INPUT_ACTION_BUTTON;
}

static void M_SuppressInChord(
    INPUT_BINDINGS *const all, const INPUT_BINDING chord, const int32_t player)
{
    for (size_t set_index = 0; set_index < all->set_count; set_index++) {
        INPUT_SET *const set = &all->sets[set_index];
        for (int32_t other = 0; other < set->schema->players; other++) {
            if (chord.device != INPUT_DEVICE_KEYBOARD && other != player) {
                continue;
            }
            for (size_t action = 0; action < set->schema->count; action++) {
                if (!M_IsButton(set, action)) {
                    continue;
                }
                ACTION_BINDINGS *const bindings =
                    M_Bindings(set, other, action);
                for (size_t i = 0; i < bindings->count; i++) {
                    if (M_InChord(bindings->bindings[i], chord)) {
                        bindings->held[i] = false;
                    }
                }
            }
        }
    }
}

// Sets whether every button binding of every set is held. Each chord is
// evaluated first, and every held chord then suppresses the bindings whose
// controls are all in it.
static void M_EvaluateBindings(
    INPUT_BINDINGS *const all, const INPUT_READING current,
    const INPUT_READING previous, const float threshold)
{
    for (size_t set_index = 0; set_index < all->set_count; set_index++) {
        INPUT_SET *const set = &all->sets[set_index];
        for (int32_t player = 0; player < set->schema->players; player++) {
            for (size_t action = 0; action < set->schema->count; action++) {
                if (!M_IsButton(set, action)) {
                    continue;
                }
                ACTION_BINDINGS *const bindings =
                    M_Bindings(set, player, action);
                for (size_t i = 0; i < bindings->count; i++) {
                    const bool down = M_ChordDown(
                        current, previous, bindings->bindings[i],
                        bindings->latched[i], player, threshold);
                    bindings->latched[i] =
                        down && bindings->bindings[i].count > 1;
                    bindings->held[i] = down;
                }
            }
        }
    }
    for (size_t set_index = 0; set_index < all->set_count; set_index++) {
        const INPUT_SET *const set = &all->sets[set_index];
        for (int32_t player = 0; player < set->schema->players; player++) {
            for (size_t action = 0; action < set->schema->count; action++) {
                const ACTION_BINDINGS *const bindings =
                    M_Bindings(set, player, action);
                for (size_t i = 0; i < bindings->count; i++) {
                    if (bindings->latched[i]) {
                        M_SuppressInChord(all, bindings->bindings[i], player);
                    }
                }
            }
        }
    }
}

static void M_GamepadStickAxes(
    const uint16_t code, int *const x_axis, int *const y_axis)
{
    if (code == GAMEPAD_LEFT_STICK) {
        *x_axis = GAMEPAD_AXIS_LEFT_STICK_X;
        *y_axis = GAMEPAD_AXIS_LEFT_STICK_Y;
    } else {
        *x_axis = GAMEPAD_AXIS_RIGHT_STICK_X;
        *y_axis = GAMEPAD_AXIS_RIGHT_STICK_Y;
    }
}

static void M_StickValue(
    const INPUT_READING reading, const ACTION_BINDINGS *const bindings,
    const int32_t player, const INPUT_DEVICE filter, const float deadzone,
    float *const out_x, float *const out_y)
{
    const INPUT_DEVICES *const devices = reading.devices;
    float best_x = 0.0f;
    float best_y = 0.0f;
    float best_mag = -1.0f;
    size_t i = 0;
    while (i < bindings->count) {
        const INPUT_BINDING binding = bindings->bindings[i];
        if (binding.count != 1) {
            i++;
        } else if (binding.device == INPUT_DEVICE_GAMEPAD) {
            if (filter == INPUT_DEVICE_COUNT
                || filter == INPUT_DEVICE_GAMEPAD) {
                int x_axis;
                int y_axis;
                M_GamepadStickAxes(binding.codes[0], &x_axis, &y_axis);
                for (size_t j = 0; j < devices->controller_count; j++) {
                    const INPUT_CONTROLLER_STATE *const state =
                        &devices->controllers[j];
                    if (state->device != INPUT_DEVICE_GAMEPAD
                        || reading.players[j] != player) {
                        continue;
                    }
                    const float x = state->axes[x_axis];
                    const float y = state->axes[y_axis];
                    const float mag = x * x + y * y;
                    if (mag > best_mag) {
                        best_mag = mag;
                        best_x = x;
                        best_y = y;
                    }
                }
            }
            i++;
        } else if (
            binding.device == INPUT_DEVICE_JOYSTICK
            && i + 1 < bindings->count) {
            const uint16_t x_code = binding.codes[0];
            const uint16_t y_code = bindings->bindings[i + 1].codes[0];
            if (filter == INPUT_DEVICE_COUNT
                || filter == INPUT_DEVICE_JOYSTICK) {
                const int x_axis = (x_code & JOY_INDEX_MASK);
                const int y_axis = (y_code & JOY_INDEX_MASK);
                for (size_t j = 0; j < devices->controller_count; j++) {
                    const INPUT_CONTROLLER_STATE *const state =
                        &devices->controllers[j];
                    if (state->device != INPUT_DEVICE_JOYSTICK
                        || reading.players[j] != player) {
                        continue;
                    }
                    const float x = state->axes[x_axis];
                    const float y = state->axes[y_axis];
                    const float mag = x * x + y * y;
                    if (mag > best_mag) {
                        best_mag = mag;
                        best_x = x;
                        best_y = y;
                    }
                }
            }
            i += 2;
        } else {
            i++;
        }
    }
    const float length = sqrtf(best_x * best_x + best_y * best_y);
    float x = 0.0f;
    float y = 0.0f;
    if (length > deadzone) {
        const float scale =
            MIN((length - deadzone) / (1.0f - deadzone), 1.0f) / length;
        x = best_x * scale;
        y = best_y * scale;
    }
    *out_x = roundf(x / INPUT_STICK_STEP) * INPUT_STICK_STEP;
    *out_y = roundf(y / INPUT_STICK_STEP) * INPUT_STICK_STEP;
}

static void M_UpdatePlayer(
    const INPUT_SET *const set, const INPUT_READING reading,
    const int32_t player, const INPUT_DEVICE filter, const float deadzone,
    void *const out)
{
    for (size_t i = 0; i < set->schema->count; i++) {
        const INPUT_ACTION *const action = &set->schema->actions[i];
        const ACTION_BINDINGS *const bindings = M_Bindings(set, player, i);
        if (action->type == INPUT_ACTION_BUTTON) {
            bool down = false;
            for (size_t j = 0; j < bindings->count && !down; j++) {
                down = bindings->held[j]
                    && (filter == INPUT_DEVICE_COUNT
                        || bindings->bindings[j].device == filter);
            }
            *(bool *)M_FieldAt(out, action->offset) = down;
        } else {
            float x;
            float y;
            M_StickValue(reading, bindings, player, filter, deadzone, &x, &y);
            *(float *)M_FieldAt(out, action->offset) = x;
            *(float *)M_FieldAt(out, action->offset + sizeof(float)) = y;
        }
    }
}

void InputBindings_Update(
    INPUT_BINDINGS *const bindings, const INPUT_READING current,
    const INPUT_READING previous, const float threshold, const float deadzone)
{
    M_EvaluateBindings(bindings, current, previous, threshold);
    for (size_t i = 0; i < bindings->set_count; i++) {
        const INPUT_SET *const set = &bindings->sets[i];
        for (int32_t player = 0; player < set->schema->players; player++) {
            void *const player_out =
                (uint8_t *)set->output + (size_t)player * set->schema->size;
            M_UpdatePlayer(
                set, current, player, INPUT_DEVICE_COUNT, deadzone, player_out);
        }
    }
}

void InputBindings_ReadDevice(
    const INPUT_BINDINGS *const bindings, const INPUT_READING reading,
    const INPUT_DEVICE device, const float deadzone, void *const out)
{
    const INPUT_SET *const set = &bindings->sets[0];
    for (int32_t player = 0; player < set->schema->players; player++) {
        void *const player_out =
            (uint8_t *)out + (size_t)player * set->schema->size;
        M_UpdatePlayer(set, reading, player, device, deadzone, player_out);
    }
}

size_t InputBindings_Get(
    const INPUT_BINDINGS *const all, const INPUT_SCHEMA *const schema,
    const int32_t player, const size_t action, INPUT_BINDING *const out,
    const size_t capacity)
{
    const ACTION_BINDINGS *const bindings =
        M_Bindings(M_FindSet(all, schema), player, action);
    const size_t count = MIN(bindings->count, capacity);
    memcpy(out, bindings->bindings, count * sizeof(INPUT_BINDING));
    return bindings->count;
}

void InputBindings_Bind(
    INPUT_BINDINGS *const all, const INPUT_SCHEMA *const schema,
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    ACTION_BINDINGS *const bindings =
        M_Bindings(M_FindSet(all, schema), player, action);
    for (size_t i = 0; i < bindings->count; i++) {
        if (M_BindingEqual(bindings->bindings[i], binding)) {
            return;
        }
    }
    size_t on_device = 0;
    for (size_t i = 0; i < bindings->count; i++) {
        on_device += bindings->bindings[i].device == binding.device;
    }
    if (on_device < INPUT_MAX_BINDINGS_PER_DEVICE) {
        bindings->bindings[bindings->count++] = binding;
        M_ClearHeld(bindings);
    }
}

void InputBindings_Unbind(
    INPUT_BINDINGS *const all, const INPUT_SCHEMA *const schema,
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    ACTION_BINDINGS *const bindings =
        M_Bindings(M_FindSet(all, schema), player, action);
    size_t write = 0;
    for (size_t i = 0; i < bindings->count; i++) {
        if (!M_BindingEqual(bindings->bindings[i], binding)) {
            bindings->bindings[write++] = bindings->bindings[i];
        }
    }
    bindings->count = write;
    M_ClearHeld(bindings);
}

void InputBindings_Reset(
    INPUT_BINDINGS *const bindings, const INPUT_SCHEMA *const schema,
    const int32_t player)
{
    M_SetDefaultsFor(M_FindSet(bindings, schema), player, player == 0);
}
