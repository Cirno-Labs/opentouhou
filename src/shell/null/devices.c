#include "shell/null/devices.h"

#include "core/base/memory.h"
#include "shell/game.h"
#include "shell/game/requests.h"

#include <string.h>

static struct {
    const INPUT_SCHEMA *schema;
    INPUT_STATE *input;
    SHELL_REQUESTS requests;
} m_Devices;

void NullShell_SetInputSchema(const INPUT_SCHEMA *const schema)
{
    Input_Destroy(m_Devices.input);
    memset(&m_Devices, 0, sizeof(m_Devices));
    m_Devices.schema = schema;
    if (schema != nullptr) {
        m_Devices.input = Input_Create(schema, &g_HeapAllocator);
    }
}

void NullShell_EndTick(void)
{
    if (m_Devices.input != nullptr) {
        Shell_ApplyQueuedBindings(
            &m_Devices.requests, m_Devices.input, m_Devices.schema);
    }
}

bool Shell_GetPadPress(INPUT_BINDING *const out)
{
    return false;
}

bool Shell_GetKeyPress(INPUT_BINDING *const out)
{
    return false;
}

void Shell_GetDeviceInput(const INPUT_DEVICE device, void *const out)
{
    if (m_Devices.schema != nullptr) {
        memset(
            out, 0, m_Devices.schema->size * (size_t)m_Devices.schema->players);
    }
}

size_t Shell_GetBindings(
    const size_t action, INPUT_BINDING *const out, const size_t capacity)
{
    if (m_Devices.input == nullptr) {
        return 0;
    }
    return InputBindings_Get(
        Input_GetBindings(m_Devices.input), m_Devices.schema, 0, action, out,
        capacity);
}

void Shell_RequestBind(const size_t action, const INPUT_BINDING binding)
{
    Shell_QueueRequest(
        &m_Devices.requests,
        (SHELL_REQUEST) { SHELL_REQUEST_BIND, action, binding });
}

void Shell_RequestUnbind(const size_t action, const INPUT_BINDING binding)
{
    Shell_QueueRequest(
        &m_Devices.requests,
        (SHELL_REQUEST) { SHELL_REQUEST_UNBIND, action, binding });
}

void Shell_RequestResetPadBindings(void)
{
    Shell_QueueRequest(
        &m_Devices.requests,
        (SHELL_REQUEST) { .type = SHELL_REQUEST_RESET_PAD });
}

bool Shell_IsFullscreen(void)
{
    return false;
}

void Shell_RequestFullscreen(const bool fullscreen)
{
}

void Shell_RequestSaveSettings(void)
{
}
