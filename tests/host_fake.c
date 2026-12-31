#include "tests/host_fake.h"

#include "core/base/assert.h"
#include "core/host/null.h"

#include <string.h>

FAKE_HOST g_FakeHost;

static HOST m_Host;

static void M_Record(
    const char kind, const int32_t player, const size_t action,
    const INPUT_BINDING binding)
{
    ASSERT(g_FakeHost.request_count < FAKE_HOST_REQUEST_COUNT);
    g_FakeHost.requests[g_FakeHost.request_count++] = (FAKE_HOST_REQUEST) {
        .kind = kind,
        .action = action,
        .binding = binding,
        .player = player,
    };
}

void FakeHost_Reset(void)
{
    memset(&g_FakeHost, 0, sizeof(g_FakeHost));
}

void FakeHost_SetDeviceInput(
    const INPUT_DEVICE device, const void *const input, const size_t size)
{
    ASSERT(device < INPUT_DEVICE_COUNT);
    ASSERT(size > 0 && size <= FAKE_HOST_DEVICE_INPUT_SIZE);
    memcpy(g_FakeHost.device_input[device], input, size);
    g_FakeHost.device_input_sizes[device] = size;
}

static bool M_GetPadPress(INPUT_BINDING *const out)
{
    const bool pending = g_FakeHost.pad_pending;
    if (pending) {
        *out = g_FakeHost.pad_press;
    }
    g_FakeHost.pad_pending = false;
    return pending;
}

static bool M_IsPadButtonHeld(const int32_t player, const INPUT_BINDING button)
{
    if (player < 0 || player >= FAKE_HOST_PLAYER_COUNT || button.count != 1) {
        return false;
    }
    const uint16_t code = button.codes[0];
    switch (button.device) {
    case INPUT_DEVICE_GAMEPAD:
        return code <= GAMEPAD_DPAD_RIGHT
            && (g_FakeHost.gamepad_held[player] >> code & 1u) != 0;
    case INPUT_DEVICE_JOYSTICK:
        return (code & JOY_TAG_MASK) == JOY_TAG_BUTTON && code < 32
            && (g_FakeHost.joystick_held[player] >> code & 1u) != 0;
    default:
        return false;
    }
}

static bool M_GetKeyPress(INPUT_BINDING *const out)
{
    const bool pending = g_FakeHost.key_pending;
    if (pending) {
        *out = g_FakeHost.key_press;
    }
    g_FakeHost.key_pending = false;
    return pending;
}

static void M_GetDeviceInput(const INPUT_DEVICE device, void *const out)
{
    ASSERT(device < INPUT_DEVICE_COUNT);
    const size_t size = g_FakeHost.device_input_sizes[device];
    ASSERT(size > 0);
    memcpy(out, g_FakeHost.device_input[device], size);
}

static size_t M_GetBindings(
    const int32_t player, const size_t action, INPUT_BINDING *const out,
    const size_t capacity)
{
    ASSERT(player >= 0 && player < FAKE_HOST_PLAYER_COUNT);
    ASSERT(action < INPUT_MAX_ACTIONS);
    const size_t count = g_FakeHost.binding_counts[player][action];
    for (size_t i = 0; i < count && i < capacity; i++) {
        out[i] = g_FakeHost.bindings[player][action][i];
    }
    return count;
}

static void M_RequestBind(
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    M_Record('b', player, action, binding);
}

static void M_RequestUnbind(
    const int32_t player, const size_t action, const INPUT_BINDING binding)
{
    M_Record('u', player, action, binding);
}

static void M_RequestResetPadBindings(void)
{
    M_Record('r', 0, 0, (INPUT_BINDING) {});
}

static bool M_GetTickRate(float *const out)
{
    const bool measured = g_FakeHost.tick_rate_measured;
    if (measured) {
        *out = g_FakeHost.tick_rate;
    }
    g_FakeHost.tick_rate_measured = false;
    return measured;
}

static bool M_IsFullscreen(void)
{
    return g_FakeHost.fullscreen;
}

static void M_RequestFullscreen(const bool fullscreen)
{
    M_Record('f', 0, fullscreen ? 1 : 0, (INPUT_BINDING) {});
}

static uint64_t M_GetWallClock(void)
{
    return g_FakeHost.wall_clock;
}

static void M_RequestSaveSettings(void)
{
    g_FakeHost.save_settings_requests++;
}

HOST *FakeHost_Edit(void)
{
    static bool made;
    if (!made) {
        made = true;
        m_Host = g_NullHost;
        m_Host.get_pad_press = M_GetPadPress;
        m_Host.is_pad_button_held = M_IsPadButtonHeld;
        m_Host.get_key_press = M_GetKeyPress;
        m_Host.get_device_input = M_GetDeviceInput;
        m_Host.get_bindings = M_GetBindings;
        m_Host.request_bind = M_RequestBind;
        m_Host.request_unbind = M_RequestUnbind;
        m_Host.request_reset_pad_bindings = M_RequestResetPadBindings;
        m_Host.get_tick_rate = M_GetTickRate;
        m_Host.is_fullscreen = M_IsFullscreen;
        m_Host.request_fullscreen = M_RequestFullscreen;
        m_Host.get_wall_clock = M_GetWallClock;
        m_Host.request_save_settings = M_RequestSaveSettings;
        Host_Use(&m_Host);
    }
    return &m_Host;
}

// Selects the host before the cases run, for the tests that need no other
// entries.
__attribute__((constructor)) static void M_UseHost(void)
{
    FakeHost_Edit();
}
