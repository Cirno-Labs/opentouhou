#include "core/input/state.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/string.h"
#include "core/config.h"
#include "core/input/backend.h"
#include "core/input/names.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    char guid[33];
    int32_t player;
} CONTROLLER_OVERRIDE;

typedef struct {
    uint32_t id;
    INPUT_DEVICE device;
    char guid[33];
    int32_t player;
    bool connected;
} CONNECTED_CONTROLLER;

struct INPUT_STATE {
    const ALLOCATOR *allocator;
    INPUT_BACKEND *backend;
    INPUT_BINDINGS *bindings;
    // Holds the schema of Input_Create.
    const INPUT_SCHEMA *schema;
    float stick_threshold;
    float stick_deadzone;
    CONTROLLER_OVERRIDE overrides[INPUT_MAX_CONTROLLERS];
    size_t override_count;
    CONNECTED_CONTROLLER connected[INPUT_MAX_CONTROLLERS];
    size_t connected_count;
    size_t next_connection_order;
    INPUT_DEVICES last_devices;
    // Holds the devices of the last Input_Update, to find when a trigger
    // goes down.
    uint8_t polled_keys[32];
    INPUT_CONTROLLER_STATE polled_controllers[INPUT_MAX_CONTROLLERS];
    size_t polled_controller_count;
    uint8_t prev_keys[32];
    uint8_t prev_gamepad_buttons[32];
    uint8_t prev_joy_buttons[32];
    uint8_t prev_joy_hats[4];
};

static const CONFIG_OPTION m_ConfigOptions[] = {
    CONFIG_FLOAT(
        INPUT_STATE, "input", "stick_threshold", stick_threshold, 0.5f, 0.0f,
        1.0f),
    CONFIG_FLOAT(
        INPUT_STATE, "input", "stick_deadzone", stick_deadzone, 0.15f, 0.0f,
        1.0f),
};

static const CONFIG_SCHEMA m_ConfigSchema =
    CONFIG_SCHEMA_OF(INPUT_STATE, m_ConfigOptions);

static void *M_FieldAt(void *const out, const size_t offset)
{
    return (uint8_t *)out + offset;
}

INPUT_STATE *Input_Create(
    const INPUT_SCHEMA *const schema, const ALLOCATOR *const allocator)
{
    INPUT_STATE *const input = Allocator_AllocZ(allocator, sizeof(INPUT_STATE));
    input->allocator = allocator;
    input->backend = InputBackend_Create(allocator);
    input->bindings = InputBindings_Create(schema, allocator);
    input->schema = schema;
    input->stick_threshold = 0.5f;
    input->stick_deadzone = 0.15f;
    return input;
}

void Input_Destroy(INPUT_STATE *const input)
{
    if (input == nullptr) {
        return;
    }
    InputBackend_Destroy(input->backend);
    InputBindings_Destroy(input->bindings);
    Allocator_Free(input->allocator, input, sizeof(INPUT_STATE));
}

void Input_AddSchema(INPUT_STATE *const input, const INPUT_SCHEMA *const schema)
{
    ASSERT(schema->players == 1);
    InputBindings_AddSchema(input->bindings, schema);
}

void Input_Read(
    const INPUT_STATE *const input, const INPUT_SCHEMA *const schema,
    void *const out)
{
    InputBindings_Read(input->bindings, schema, out);
}

INPUT_BINDINGS *Input_GetBindings(const INPUT_STATE *const input)
{
    return input->bindings;
}

void Input_Load(INPUT_STATE *const input, const INI *const ini)
{
    Config_Load(&m_ConfigSchema, ini, input);
    InputBindings_Load(input->bindings, ini);
    input->override_count = 0;
    for (int32_t player = 0; player < input->schema->players; player++) {
        char key[16];
        snprintf(key, sizeof(key), "p%d_controllers", player + 1);
        const char *const guids = Ini_Get(ini, "input", key);
        if (guids == nullptr) {
            continue;
        }
        const char *p = guids;
        while (*p != '\0') {
            while (*p == ' ' || *p == '\t' || *p == ',') {
                p++;
            }
            const char *start = p;
            while (*p != '\0' && *p != ',') {
                p++;
            }
            const char *end = p;
            while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
                end--;
            }
            if (end > start && input->override_count < INPUT_MAX_CONTROLLERS) {
                CONTROLLER_OVERRIDE *const o =
                    &input->overrides[input->override_count++];
                const size_t length = MIN((size_t)(end - start), 32u);
                memcpy(o->guid, start, length);
                o->guid[length] = '\0';
                o->player = player;
            }
        }
    }
}

void Input_Save(const INPUT_STATE *const input, INI *const ini)
{
    Config_Save(&m_ConfigSchema, ini, input);
    InputBindings_Save(input->bindings, ini);
    for (int32_t player = 0; player < input->schema->players; player++) {
        char text[512] = "";
        size_t length = 0;
        for (size_t i = 0; i < input->override_count; i++) {
            if (input->overrides[i].player != player) {
                continue;
            }
            const size_t guid_length = strlen(input->overrides[i].guid);
            if (length + guid_length + 2 >= sizeof(text)) {
                continue;
            }
            if (length > 0) {
                text[length++] = ',';
                text[length++] = ' ';
            }
            memcpy(text + length, input->overrides[i].guid, guid_length);
            length += guid_length;
            text[length] = '\0';
        }
        char key[16];
        snprintf(key, sizeof(key), "p%d_controllers", player + 1);
        Ini_Set(ini, "input", key, text);
    }
}

static bool M_Bit(const uint8_t *const bits, const int index)
{
    return (bits[index / 8] & (1u << (index % 8))) != 0;
}

static void M_SetBit(uint8_t *const bits, const int index)
{
    bits[index / 8] |= (uint8_t)(1u << (index % 8));
}

static int32_t M_PlayerOf(const INPUT_STATE *const input, const uint32_t id)
{
    for (size_t i = 0; i < input->connected_count; i++) {
        if (input->connected[i].id == id && input->connected[i].connected) {
            return input->connected[i].player;
        }
    }
    return -1;
}

static int32_t M_OverridePlayer(
    const INPUT_STATE *const input, const char *const guid)
{
    for (size_t i = 0; i < input->override_count; i++) {
        if (strcmp(input->overrides[i].guid, guid) == 0) {
            return input->overrides[i].player;
        }
    }
    return -1;
}

static void M_TrackControllers(
    INPUT_STATE *const input, const INPUT_DEVICES *const devices)
{
    for (size_t i = 0; i < input->connected_count; i++) {
        input->connected[i].connected = false;
    }
    for (size_t i = 0; i < devices->controller_count; i++) {
        const INPUT_CONTROLLER_STATE *const state = &devices->controllers[i];
        CONNECTED_CONTROLLER *entry = nullptr;
        for (size_t j = 0; j < input->connected_count; j++) {
            if (input->connected[j].id == state->id) {
                entry = &input->connected[j];
                break;
            }
        }
        if (entry == nullptr
            && input->connected_count < INPUT_MAX_CONTROLLERS) {
            entry = &input->connected[input->connected_count++];
            entry->id = state->id;
            entry->device = state->device;
            memcpy(entry->guid, state->guid, sizeof(entry->guid));
            const int32_t overridden = M_OverridePlayer(input, state->guid);
            if (overridden >= 0) {
                entry->player = overridden;
            } else if (input->schema->players == 1) {
                entry->player = 0;
            } else {
                const size_t order = input->next_connection_order
                    % (size_t)input->schema->players;
                entry->player = (int32_t)order;
                input->next_connection_order++;
            }
        }
        if (entry != nullptr) {
            entry->connected = true;
        }
    }
}

// Sets the player of each controller of devices into players, for a
// reading of the bindings.
static INPUT_READING M_Reading(
    const INPUT_STATE *const input, const INPUT_DEVICES *const devices,
    int32_t players[INPUT_MAX_CONTROLLERS])
{
    ASSERT(devices->controller_count <= INPUT_MAX_CONTROLLERS);
    for (size_t i = 0; i < devices->controller_count; i++) {
        players[i] = M_PlayerOf(input, devices->controllers[i].id);
    }
    return (INPUT_READING) { .devices = devices, .players = players };
}

void Input_Update(INPUT_STATE *const input, void *const out)
{
    INPUT_DEVICES devices;
    InputBackend_Poll(input->backend, &devices);
    M_TrackControllers(input, &devices);
    input->last_devices = devices;
    INPUT_DEVICES previous = {
        .controllers = input->polled_controllers,
        .controller_count = input->polled_controller_count,
    };
    memcpy(previous.keys, input->polled_keys, sizeof(previous.keys));
    int32_t players[INPUT_MAX_CONTROLLERS];
    int32_t previous_players[INPUT_MAX_CONTROLLERS];
    InputBindings_Update(
        input->bindings, M_Reading(input, &devices, players),
        M_Reading(input, &previous, previous_players), input->stick_threshold,
        input->stick_deadzone);
    memcpy(input->polled_keys, devices.keys, sizeof(input->polled_keys));
    input->polled_controller_count =
        MIN(devices.controller_count, (size_t)INPUT_MAX_CONTROLLERS);
    memcpy(
        input->polled_controllers, devices.controllers,
        input->polled_controller_count * sizeof(INPUT_CONTROLLER_STATE));
    InputBindings_Read(input->bindings, input->schema, out);
}

void Input_GetDevice(
    const INPUT_STATE *const input, const INPUT_DEVICE device, void *const out)
{
    int32_t players[INPUT_MAX_CONTROLLERS];
    const INPUT_READING reading =
        M_Reading(input, &input->last_devices, players);
    InputBindings_ReadDevice(
        input->bindings, reading, device, input->stick_deadzone, out);
}

void Input_Debounce(
    const INPUT_SCHEMA *const schema, const void *const previous,
    const void *const current, void *const out)
{
    for (size_t i = 0; i < schema->count; i++) {
        const INPUT_ACTION *const action = &schema->actions[i];
        if (action->type == INPUT_ACTION_BUTTON) {
            const bool was =
                *(const bool *)((const uint8_t *)previous + action->offset);
            const bool is =
                *(const bool *)((const uint8_t *)current + action->offset);
            *(bool *)M_FieldAt(out, action->offset) = is && !was;
        } else {
            *(float *)M_FieldAt(out, action->offset) = 0.0f;
            *(float *)M_FieldAt(out, action->offset + sizeof(float)) = 0.0f;
        }
    }
}

size_t Input_ListControllers(
    const INPUT_STATE *const input, INPUT_CONTROLLER *const out,
    const size_t capacity)
{
    size_t count = 0;
    for (size_t i = 0; i < input->connected_count && count < capacity; i++) {
        if (!input->connected[i].connected) {
            continue;
        }
        const CONNECTED_CONTROLLER *const entry = &input->connected[i];
        const char *name = "";
        for (size_t j = 0; j < input->last_devices.controller_count; j++) {
            if (input->last_devices.controllers[j].id == entry->id) {
                name = input->last_devices.controllers[j].name;
                break;
            }
        }
        out[count++] = (INPUT_CONTROLLER) {
            .id = entry->id,
            .device = entry->device,
            .name = name,
            .player = entry->player,
        };
    }
    return count;
}

void Input_AssignController(
    INPUT_STATE *const input, const uint32_t id, const int32_t player)
{
    for (size_t i = 0; i < input->connected_count; i++) {
        if (input->connected[i].id != id) {
            continue;
        }
        input->connected[i].player = player;
        CONTROLLER_OVERRIDE *entry = nullptr;
        for (size_t j = 0; j < input->override_count; j++) {
            if (strcmp(input->overrides[j].guid, input->connected[i].guid)
                == 0) {
                entry = &input->overrides[j];
                break;
            }
        }
        if (entry == nullptr && input->override_count < INPUT_MAX_CONTROLLERS) {
            entry = &input->overrides[input->override_count++];
            memcpy(entry->guid, input->connected[i].guid, sizeof(entry->guid));
        }
        if (entry != nullptr) {
            entry->player = player;
        }
        return;
    }
}

static INPUT_BINDING M_KeyboardChord(
    const uint8_t *const keys, const uint16_t trigger)
{
    INPUT_BINDING chord = { .device = INPUT_DEVICE_KEYBOARD };
    const bool modifier = Input_IsModifierKey(trigger);
    const uint16_t trigger_index = Input_GetModifierIndex(trigger);
    for (uint16_t i = 0; i < KEY_MODIFIER_COUNT; i++) {
        if (modifier && trigger_index == i) {
            continue;
        }
        const uint16_t generic = KEY_GENERIC_MODIFIERS + i;
        if (Input_IsKeyDown(keys, generic)
            && chord.count < INPUT_CHORD_MAX - 1) {
            chord.codes[chord.count++] = generic;
        }
    }
    chord.codes[chord.count++] = trigger;
    return chord;
}

static bool M_LastPressedKey(
    INPUT_STATE *const input, const INPUT_DEVICES *const devices,
    INPUT_BINDING *const out)
{
    int key = -1;
    int modifier = -1;
    for (int code = 0; code < 256; code++) {
        if (!M_Bit(devices->keys, code) || M_Bit(input->prev_keys, code)) {
            continue;
        }
        if (Input_IsModifierKey((uint16_t)code)) {
            modifier = code;
        } else {
            key = code;
        }
    }
    memcpy(input->prev_keys, devices->keys, sizeof(input->prev_keys));
    const int trigger = key >= 0 ? key : modifier;
    if (trigger < 0) {
        return false;
    }
    *out = M_KeyboardChord(devices->keys, (uint16_t)trigger);
    return true;
}

// Builds the chord that ends with trigger and starts with the other held
// controls, which held lists in ascending code order.
static INPUT_BINDING M_ControllerChord(
    const INPUT_DEVICE device, const uint16_t *const held,
    const size_t held_count, const uint16_t trigger)
{
    INPUT_BINDING chord = { .device = device };
    for (size_t i = 0; i < held_count && chord.count < INPUT_CHORD_MAX - 1;
         i++) {
        if (held[i] != trigger) {
            chord.codes[chord.count++] = held[i];
        }
    }
    chord.codes[chord.count++] = trigger;
    return chord;
}

static bool M_LastPressedGamepad(
    INPUT_STATE *const input, const INPUT_DEVICES *const devices,
    INPUT_BINDING *const out)
{
    uint8_t buttons[32] = {};
    for (size_t i = 0; i < devices->controller_count; i++) {
        if (devices->controllers[i].device != INPUT_DEVICE_GAMEPAD) {
            continue;
        }
        for (int bit = 0; bit <= GAMEPAD_DPAD_RIGHT; bit++) {
            if (M_Bit(devices->controllers[i].buttons, bit)) {
                M_SetBit(buttons, bit);
            }
        }
    }
    uint16_t held[GAMEPAD_DPAD_RIGHT + 1];
    size_t held_count = 0;
    int trigger = -1;
    for (int code = 0; code <= GAMEPAD_DPAD_RIGHT; code++) {
        if (!M_Bit(buttons, code)) {
            continue;
        }
        held[held_count++] = (uint16_t)code;
        if (!M_Bit(input->prev_gamepad_buttons, code)) {
            trigger = code;
        }
    }
    memcpy(
        input->prev_gamepad_buttons, buttons,
        sizeof(input->prev_gamepad_buttons));
    if (trigger < 0) {
        return false;
    }
    *out = M_ControllerChord(
        INPUT_DEVICE_GAMEPAD, held, held_count, (uint16_t)trigger);
    return true;
}

static bool M_LastPressedJoystick(
    INPUT_STATE *const input, const INPUT_DEVICES *const devices,
    INPUT_BINDING *const out)
{
    uint8_t buttons[32] = {};
    uint8_t hats[4] = {};
    for (size_t i = 0; i < devices->controller_count; i++) {
        if (devices->controllers[i].device != INPUT_DEVICE_JOYSTICK) {
            continue;
        }
        for (int bit = 0; bit < 256; bit++) {
            if (M_Bit(devices->controllers[i].buttons, bit)) {
                M_SetBit(buttons, bit);
            }
        }
        for (int hat = 0; hat < 4; hat++) {
            hats[hat] |= devices->controllers[i].hats[hat];
        }
    }
    uint16_t held[256 + 16];
    size_t held_count = 0;
    bool found = false;
    uint16_t trigger = 0;
    for (int code = 0; code < 256; code++) {
        if (!M_Bit(buttons, code)) {
            continue;
        }
        held[held_count++] = Input_JoyButton(code);
        if (!M_Bit(input->prev_joy_buttons, code)) {
            found = true;
            trigger = Input_JoyButton(code);
        }
    }
    for (int hat = 0; hat < 4; hat++) {
        for (int dir = 0; dir < 4; dir++) {
            const int bit = Input_GetHatBit(dir);
            if ((hats[hat] & (1u << bit)) == 0) {
                continue;
            }
            held[held_count++] = Input_JoyHatDir(hat, dir);
            if ((input->prev_joy_hats[hat] & (1u << bit)) == 0) {
                found = true;
                trigger = Input_JoyHatDir(hat, dir);
            }
        }
    }
    memcpy(input->prev_joy_buttons, buttons, sizeof(input->prev_joy_buttons));
    memcpy(input->prev_joy_hats, hats, sizeof(input->prev_joy_hats));
    if (!found) {
        return false;
    }
    *out = M_ControllerChord(INPUT_DEVICE_JOYSTICK, held, held_count, trigger);
    return true;
}

bool Input_LastPressed(
    INPUT_STATE *const input, const INPUT_DEVICE device,
    INPUT_BINDING *const out)
{
    INPUT_DEVICES devices;
    InputBackend_Poll(input->backend, &devices);
    M_TrackControllers(input, &devices);
    switch (device) {
    case INPUT_DEVICE_KEYBOARD:
        return M_LastPressedKey(input, &devices, out);
    case INPUT_DEVICE_GAMEPAD:
        return M_LastPressedGamepad(input, &devices, out);
    case INPUT_DEVICE_JOYSTICK:
        return M_LastPressedJoystick(input, &devices, out);
    case INPUT_DEVICE_COUNT:
        break;
    }
    return false;
}
