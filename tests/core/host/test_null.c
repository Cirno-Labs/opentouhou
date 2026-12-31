#include "tests/host_fake.h"
#include "tests/test.h"

#include "core/base/memory.h"
#include "core/host/null.h"

#include <string.h>

typedef struct {
    bool shoot;
    bool bomb;
} GAME_INPUT;

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(GAME_INPUT, shoot, "z", "south", "joy_button_0"),
    INPUT_BUTTON(GAME_INPUT, bomb, "x", "east", "joy_button_1"),
};

static const INPUT_SCHEMA m_Schema = INPUT_SCHEMA_OF(GAME_INPUT, m_Actions, 1);

// Puts the null host's own input entries back in the host before the cases
// run, as the cases check them.
__attribute__((constructor)) static void M_UseHost(void)
{
    HOST *const host = FakeHost_Edit();
    host->get_device_input = g_NullHost.get_device_input;
    host->get_bindings = g_NullHost.get_bindings;
    host->request_bind = g_NullHost.request_bind;
    host->request_unbind = g_NullHost.request_unbind;
    host->request_reset_pad_bindings = g_NullHost.request_reset_pad_bindings;
}

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING binding = {};
    CHECK(Input_BindingFromName(name, &binding));
    return binding;
}

// Checks the names of the bindings of action, joined by ", ".
static void M_CheckBindings(const size_t action, const char *const names)
{
    INPUT_BINDING bindings[16];
    const size_t count = Host_GetBindings(0, action, bindings, 16);
    char joined[256] = "";
    for (size_t i = 0; i < count; i++) {
        char name[INPUT_BINDING_NAME_SIZE];
        Input_BindingName(bindings[i], name);
        if (i != 0) {
            strcat(joined, ", ");
        }
        strcat(joined, name);
    }
    CHECK_EQ_STR(joined, names);
}

TEST(bindings_start_at_the_defaults)
{
    NullHost_SetInputSchema(&m_Schema);
    M_CheckBindings(1, "x, east, joy_button_1");
    NullHost_SetInputSchema(nullptr);
    M_CheckBindings(1, "");
}

TEST(requests_take_effect_at_the_end_of_the_tick)
{
    NullHost_SetInputSchema(&m_Schema);
    Host_RequestUnbind(0, 0, M_Binding("south"));
    Host_RequestBind(0, 0, M_Binding("north"));
    M_CheckBindings(0, "z, south, joy_button_0");
    NullHost_EndTick();
    M_CheckBindings(0, "z, joy_button_0, north");
    Host_RequestResetPadBindings();
    NullHost_EndTick();
    M_CheckBindings(0, "south, joy_button_0, z");
    NullHost_SetInputSchema(nullptr);
}

TEST(device_input_is_zero)
{
    NullHost_SetInputSchema(&m_Schema);
    GAME_INPUT input;
    memset(&input, 0xff, sizeof(input));
    Host_GetDeviceInput(INPUT_DEVICE_KEYBOARD, &input);
    CHECK(!input.shoot && !input.bomb);
    NullHost_SetInputSchema(nullptr);
}

TEST(no_pad_button_is_held)
{
    NullHost_SetInputSchema(&m_Schema);
    CHECK(!g_NullHost.is_pad_button_held(0, M_Binding("south")));
    CHECK(!g_NullHost.is_pad_button_held(0, M_Binding("joy_button_0")));
    NullHost_SetInputSchema(nullptr);
}
