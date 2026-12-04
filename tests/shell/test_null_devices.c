#include "tests/test.h"

#include "core/base/memory.h"
#include "shell/game.h"
#include "shell/null/devices.h"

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
    const size_t count = Shell_GetBindings(action, bindings, 16);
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
    NullShell_SetInputSchema(&m_Schema);
    M_CheckBindings(1, "x, east, joy_button_1");
    NullShell_SetInputSchema(nullptr);
    M_CheckBindings(1, "");
}

TEST(requests_take_effect_at_the_end_of_the_tick)
{
    NullShell_SetInputSchema(&m_Schema);
    Shell_RequestUnbind(0, M_Binding("south"));
    Shell_RequestBind(0, M_Binding("north"));
    M_CheckBindings(0, "z, south, joy_button_0");
    NullShell_EndTick();
    M_CheckBindings(0, "z, joy_button_0, north");
    Shell_RequestResetPadBindings();
    NullShell_EndTick();
    M_CheckBindings(0, "south, joy_button_0, z");
    NullShell_SetInputSchema(nullptr);
}

TEST(device_input_is_zero)
{
    NullShell_SetInputSchema(&m_Schema);
    GAME_INPUT input;
    memset(&input, 0xff, sizeof(input));
    Shell_GetDeviceInput(INPUT_DEVICE_KEYBOARD, &input);
    CHECK(!input.shoot && !input.bomb);
    NullShell_SetInputSchema(nullptr);
}
