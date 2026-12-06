#include "shell/game/input.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "shell/game/clock.h"
#include "shell/game/requests.h"

#include <stdint.h>
#include <string.h>

static const INPUT_SCHEMA *m_Schema;
static INPUT_STATE *m_Input;
// Holds m_Schema->players input structs, one after another.
static void *m_TickInput;
// Holds the input structs of each device kind, as Input_GetDevice writes
// them.
static void *m_DeviceInput[INPUT_DEVICE_COUNT];
static SHELL_HOTKEYS m_Hotkeys;
static SHELL_INPUT_PRESSES m_Presses;
static SHELL_REQUESTS m_Requests;

static size_t M_GetInputSize(void)
{
    return m_Schema->size * (size_t)m_Schema->players;
}

void Shell_OpenInput(const INPUT_SCHEMA *const schema, const INI *const ini)
{
    m_Schema = schema;
    m_Input = Input_Create(schema, &g_HeapAllocator);
    Input_AddSchema(m_Input, &g_ShellHotkeysSchema);
    Input_Load(m_Input, ini);
    m_TickInput = Allocator_AllocZ(&g_HeapAllocator, M_GetInputSize());
    for (int device = 0; device < INPUT_DEVICE_COUNT; device++) {
        m_DeviceInput[device] =
            Allocator_AllocZ(&g_HeapAllocator, M_GetInputSize());
    }
}

void Shell_SaveInput(INI *const ini)
{
    Input_Save(m_Input, ini);
}

// Writes the schema's clock fields into every player's copy of
// m_TickInput, by role.
static void M_FillClocks(void)
{
    if (m_Schema->clock_count == 0) {
        return;
    }
    const uint64_t frame_us = Shell_GetWallClock() * 1000;
    const uint64_t start_us = Shell_GetStartTime();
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

SHELL_HOTKEYS Shell_SampleInput(void)
{
    Input_Update(m_Input, m_TickInput);
    M_FillClocks();
    for (int device = 0; device < INPUT_DEVICE_COUNT; device++) {
        Input_GetDevice(m_Input, device, m_DeviceInput[device]);
    }
    SHELL_HOTKEYS hotkeys;
    SHELL_HOTKEYS edges = {};
    Input_Read(m_Input, &g_ShellHotkeysSchema, &hotkeys);
    Input_Debounce(&g_ShellHotkeysSchema, &m_Hotkeys, &hotkeys, &edges);
    m_Hotkeys = hotkeys;
    Shell_PollPresses(&m_Presses, m_Input, &g_ShellHotkeysSchema);
    return edges;
}

const void *Shell_GetTickInput(void)
{
    return m_TickInput;
}

void Shell_ApplyInputRequests(void)
{
    Shell_ClearPresses(&m_Presses);
    Shell_ApplyQueuedBindings(&m_Requests, m_Input, m_Schema);
}

void Shell_CloseInput(void)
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

bool Shell_GetPadPress(INPUT_BINDING *const out)
{
    if (m_Presses.pad_pending) {
        *out = m_Presses.pad;
    }
    return m_Presses.pad_pending;
}

bool Shell_GetKeyPress(INPUT_BINDING *const out)
{
    if (m_Presses.key_pending) {
        *out = m_Presses.key;
    }
    return m_Presses.key_pending;
}

void Shell_GetDeviceInput(const INPUT_DEVICE device, void *const out)
{
    ASSERT(device < INPUT_DEVICE_COUNT);
    memcpy(out, m_DeviceInput[device], M_GetInputSize());
}

size_t Shell_GetBindings(
    const size_t action, INPUT_BINDING *const out, const size_t capacity)
{
    ASSERT(action < m_Schema->count);
    INPUT_BINDINGS *const all = Input_GetBindings(m_Input);
    return InputBindings_Get(all, m_Schema, 0, action, out, capacity);
}

void Shell_RequestBind(const size_t action, const INPUT_BINDING binding)
{
    ASSERT(action < m_Schema->count);
    const SHELL_REQUEST request = { SHELL_REQUEST_BIND, action, binding };
    Shell_QueueRequest(&m_Requests, request);
}

void Shell_RequestUnbind(const size_t action, const INPUT_BINDING binding)
{
    ASSERT(action < m_Schema->count);
    const SHELL_REQUEST request = { SHELL_REQUEST_UNBIND, action, binding };
    Shell_QueueRequest(&m_Requests, request);
}

void Shell_RequestResetPadBindings(void)
{
    const SHELL_REQUEST request = { .type = SHELL_REQUEST_RESET_PAD };
    Shell_QueueRequest(&m_Requests, request);
}
