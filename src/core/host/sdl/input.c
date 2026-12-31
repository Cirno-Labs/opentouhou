#include "core/host/sdl/input.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host/requests.h"
#include "core/host/sdl/clock.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <string.h>

// The input backend tracks no more controllers than this, its private
// INPUT_MAX_CONTROLLERS.
#define M_MAX_CONTROLLERS 16

// Holds the pad buttons that the controllers of one player held.
typedef struct {
    // Holds a bit per gamepad button, GAMEPAD_SOUTH to GAMEPAD_DPAD_RIGHT.
    uint32_t gamepad;
    // Holds a bit per joystick button, for the first 256.
    uint8_t joystick[32];
} M_PAD_BUTTONS;

static const SDL_GamepadButton m_GamepadButtons[] = {
    [GAMEPAD_SOUTH] = SDL_GAMEPAD_BUTTON_SOUTH,
    [GAMEPAD_EAST] = SDL_GAMEPAD_BUTTON_EAST,
    [GAMEPAD_WEST] = SDL_GAMEPAD_BUTTON_WEST,
    [GAMEPAD_NORTH] = SDL_GAMEPAD_BUTTON_NORTH,
    [GAMEPAD_LEFT_SHOULDER] = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    [GAMEPAD_RIGHT_SHOULDER] = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    [GAMEPAD_BACK] = SDL_GAMEPAD_BUTTON_BACK,
    [GAMEPAD_START] = SDL_GAMEPAD_BUTTON_START,
    [GAMEPAD_GUIDE] = SDL_GAMEPAD_BUTTON_GUIDE,
    [GAMEPAD_LEFT_STICK_PRESS] = SDL_GAMEPAD_BUTTON_LEFT_STICK,
    [GAMEPAD_RIGHT_STICK_PRESS] = SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    [GAMEPAD_DPAD_UP] = SDL_GAMEPAD_BUTTON_DPAD_UP,
    [GAMEPAD_DPAD_DOWN] = SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    [GAMEPAD_DPAD_LEFT] = SDL_GAMEPAD_BUTTON_DPAD_LEFT,
    [GAMEPAD_DPAD_RIGHT] = SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
};

static const INPUT_SCHEMA *m_Schema;
static INPUT_STATE *m_Input;
static void *m_TickInput;
static void *m_DeviceInput[INPUT_DEVICE_COUNT];
static SDL_HOST_HOTKEYS m_Hotkeys;
static HOST_INPUT_PRESSES m_Presses;
static HOST_REQUESTS m_Requests;
static M_PAD_BUTTONS m_PadButtons[INPUT_MAX_PLAYERS];

static size_t M_GetInputSize(void)
{
    return m_Schema->size * (size_t)m_Schema->players;
}

void SdlHost_OpenInput(const INPUT_SCHEMA *const schema, const INI *const ini)
{
    m_Schema = schema;
    m_Input = Input_Create(schema, &g_HeapAllocator);
    Input_AddSchema(m_Input, &g_SdlHostHotkeysSchema);
    Input_Load(m_Input, ini);
    m_TickInput = Allocator_AllocZ(&g_HeapAllocator, M_GetInputSize());
    for (int device = 0; device < INPUT_DEVICE_COUNT; device++) {
        m_DeviceInput[device] =
            Allocator_AllocZ(&g_HeapAllocator, M_GetInputSize());
    }
}

void SdlHost_SaveInput(INI *const ini)
{
    Input_Save(m_Input, ini);
}

static void M_FillClocks(void)
{
    if (m_Schema->clock_count == 0) {
        return;
    }
    const uint64_t frame_us = SdlHost_GetWallClock() * 1000;
    const uint64_t start_us = SdlHost_GetStartTime();
    for (int32_t player = 0; player < m_Schema->players; player++) {
        const size_t player_offset = (size_t)player * m_Schema->size;
        uint8_t *const out = (uint8_t *)m_TickInput + player_offset;
        for (size_t i = 0; i < m_Schema->clock_count; i++) {
            const INPUT_CLOCK_FIELD *const field = &m_Schema->clocks[i];
            const bool start = field->role == INPUT_CLOCK_HOST_ORIGIN;
            *(uint64_t *)(out + field->offset) = start ? start_us : frame_us;
        }
    }
}

static void M_SampleGamepad(const SDL_JoystickID id, M_PAD_BUTTONS *const held)
{
    SDL_Gamepad *const gamepad = SDL_GetGamepadFromID(id);
    if (gamepad == nullptr) {
        return;
    }
    for (size_t code = 0; code < ARRAY_SIZE(m_GamepadButtons); code++) {
        if (SDL_GetGamepadButton(gamepad, m_GamepadButtons[code])) {
            held->gamepad |= 1u << code;
        }
    }
}

static void M_SampleJoystick(const SDL_JoystickID id, M_PAD_BUTTONS *const held)
{
    SDL_Joystick *const joystick = SDL_GetJoystickFromID(id);
    if (joystick == nullptr) {
        return;
    }
    const int count = SDL_GetNumJoystickButtons(joystick);
    const int capacity = (int)sizeof(held->joystick) * 8;
    for (int i = 0; i < count && i < capacity; i++) {
        if (SDL_GetJoystickButton(joystick, i)) {
            held->joystick[i / 8] |= (uint8_t)(1u << (i % 8));
        }
    }
}

// Reads the buttons of each assigned controller from SDL's state of this
// display frame into the buttons of its player.
static void M_SamplePadButtons(void)
{
    memset(m_PadButtons, 0, sizeof(m_PadButtons));
    INPUT_CONTROLLER controllers[M_MAX_CONTROLLERS];
    const size_t count =
        Input_ListControllers(m_Input, controllers, ARRAY_SIZE(controllers));
    for (size_t i = 0; i < count; i++) {
        const INPUT_CONTROLLER *const controller = &controllers[i];
        if (controller->player < 0 || controller->player >= INPUT_MAX_PLAYERS) {
            continue;
        }
        M_PAD_BUTTONS *const held = &m_PadButtons[controller->player];
        const SDL_JoystickID id = (SDL_JoystickID)controller->id;
        if (controller->device == INPUT_DEVICE_GAMEPAD) {
            M_SampleGamepad(id, held);
        } else if (controller->device == INPUT_DEVICE_JOYSTICK) {
            M_SampleJoystick(id, held);
        }
    }
}

SDL_HOST_HOTKEYS SdlHost_SampleInput(void)
{
    Input_Update(m_Input, m_TickInput);
    M_SamplePadButtons();
    M_FillClocks();
    for (int device = 0; device < INPUT_DEVICE_COUNT; device++) {
        Input_GetDevice(m_Input, device, m_DeviceInput[device]);
    }
    SDL_HOST_HOTKEYS hotkeys;
    SDL_HOST_HOTKEYS edges = {};
    Input_Read(m_Input, &g_SdlHostHotkeysSchema, &hotkeys);
    Input_Debounce(&g_SdlHostHotkeysSchema, &m_Hotkeys, &hotkeys, &edges);
    m_Hotkeys = hotkeys;
    HostRequests_PollPresses(&m_Presses, m_Input, &g_SdlHostHotkeysSchema);
    return edges;
}

const void *SdlHost_GetTickInput(void)
{
    return m_TickInput;
}

void SdlHost_ApplyInputRequests(void)
{
    HostRequests_ClearPresses(&m_Presses);
    HostRequests_ApplyQueuedBindings(&m_Requests, m_Input, m_Schema);
}

void SdlHost_CloseInput(void)
{
    if (m_TickInput != nullptr) {
        Allocator_Free(&g_HeapAllocator, m_TickInput, M_GetInputSize());
    }
    for (int device = 0; device < INPUT_DEVICE_COUNT; device++) {
        if (m_DeviceInput[device] != nullptr) {
            Allocator_Free(
                &g_HeapAllocator, m_DeviceInput[device], M_GetInputSize());
        }
    }
    Input_Destroy(m_Input);
}

bool SdlHost_GetPadPress(INPUT_BINDING *const out)
{
    if (m_Presses.pad_pending) {
        *out = m_Presses.pad;
    }
    return m_Presses.pad_pending;
}

bool SdlHost_IsPadButtonHeld(const int32_t player, const INPUT_BINDING button)
{
    if (player < 0 || player >= m_Schema->players || button.count != 1) {
        return false;
    }
    const M_PAD_BUTTONS *const held = &m_PadButtons[player];
    const uint16_t code = button.codes[0];
    const size_t joystick_count = sizeof(held->joystick) * 8;
    switch (button.device) {
    case INPUT_DEVICE_GAMEPAD:
        return code <= GAMEPAD_DPAD_RIGHT && (held->gamepad >> code & 1u) != 0;
    case INPUT_DEVICE_JOYSTICK:
        return (code & JOY_TAG_MASK) == JOY_TAG_BUTTON && code < joystick_count
            && (held->joystick[code / 8] >> (code % 8) & 1u) != 0;
    default:
        return false;
    }
}

bool SdlHost_GetKeyPress(INPUT_BINDING *const out)
{
    if (m_Presses.key_pending) {
        *out = m_Presses.key;
    }
    return m_Presses.key_pending;
}

void SdlHost_GetDeviceInput(const INPUT_DEVICE device, void *const out)
{
    ASSERT(device < INPUT_DEVICE_COUNT);
    memcpy(out, m_DeviceInput[device], M_GetInputSize());
}

size_t SdlHost_GetBindings(
    const int32_t player, const size_t action, INPUT_BINDING *const out,
    const size_t capacity)
{
    ASSERT(player >= 0 && player < m_Schema->players);
    ASSERT(action < m_Schema->count);
    INPUT_BINDINGS *const all = Input_GetBindings(m_Input);
    return InputBindings_Get(all, m_Schema, player, action, out, capacity);
}

void SdlHost_RequestBind(
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    ASSERT(player >= 0 && player < m_Schema->players);
    ASSERT(action < m_Schema->count);
    const HOST_REQUEST request = {
        .type = HOST_REQUEST_BIND,
        .action = action,
        .binding = binding,
        .player = player,
    };
    HostRequests_Queue(&m_Requests, request);
}

void SdlHost_RequestUnbind(
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    ASSERT(player >= 0 && player < m_Schema->players);
    ASSERT(action < m_Schema->count);
    const HOST_REQUEST request = {
        .type = HOST_REQUEST_UNBIND,
        .action = action,
        .binding = binding,
        .player = player,
    };
    HostRequests_Queue(&m_Requests, request);
}

void SdlHost_RequestResetPadBindings(void)
{
    const HOST_REQUEST request = { .type = HOST_REQUEST_RESET_PAD };
    HostRequests_Queue(&m_Requests, request);
}
