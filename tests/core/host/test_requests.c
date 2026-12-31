#include "tests/input_backend_fake.h"
#include "tests/test.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/requests.h"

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

typedef struct {
    bool screenshot;
} SDL_HOST_HOTKEYS;

static const INPUT_ACTION m_HotkeyActions[] = {
    INPUT_BUTTON(SDL_HOST_HOTKEYS, screenshot, "f12", nullptr, nullptr),
};

static const INPUT_SCHEMA m_Hotkeys =
    INPUT_SCHEMA_OF(SDL_HOST_HOTKEYS, m_HotkeyActions, 1);

static INPUT_STATE *M_CreateInput(void)
{
    INPUT_STATE *const input = Input_Create(&m_Schema, &g_HeapAllocator);
    Input_AddSchema(input, &m_Hotkeys);
    return input;
}

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING binding = {};
    CHECK(Input_BindingFromName(name, &binding));
    return binding;
}

static void M_CheckName(const INPUT_BINDING binding, const char *const name)
{
    char out[INPUT_BINDING_NAME_SIZE];
    Input_BindingName(binding, out);
    CHECK_EQ_STR(out, name);
}

// Writes the names of the bindings of action, joined by ", ".
static void M_CheckBindings(
    const INPUT_STATE *const input, const size_t action,
    const char *const names)
{
    INPUT_BINDING bindings[16];
    const size_t count = InputBindings_Get(
        Input_GetBindings(input), &m_Schema, 0, action, bindings, 16);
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

TEST(a_pad_press_gives_its_one_control)
{
    INPUT_STATE *const input = M_CreateInput();
    FakeInput_Connect(1, INPUT_DEVICE_GAMEPAD, "pad", "aabb");
    INPUT_BINDING press;
    CHECK(!HostRequests_ReadPadPress(input, &press));
    FakeInput_SetButton(1, 0, true);
    CHECK(HostRequests_ReadPadPress(input, &press));
    M_CheckName(press, "south");
    CHECK(!HostRequests_ReadPadPress(input, &press));
    FakeInput_SetButton(1, 1, true);
    CHECK(HostRequests_ReadPadPress(input, &press));
    M_CheckName(press, "east");
    FakeInput_Disconnect(1);
    Input_Destroy(input);
}

TEST(press_snapshots_keep_unbound_keys_until_a_tick)
{
    INPUT_STATE *const input = M_CreateInput();
    HOST_INPUT_PRESSES presses = {};
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(!presses.key_pending && !presses.pad_pending);
    FakeInput_SetKey(4, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(presses.key_pending);
    M_CheckName(presses.key, "a");
    FakeInput_SetKey(4, false);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(presses.key_pending);
    FakeInput_SetKey(5, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    M_CheckName(presses.key, "a");
    HostRequests_ClearPresses(&presses);
    CHECK(!presses.key_pending && !presses.pad_pending);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(!presses.key_pending);
    FakeInput_SetKey(5, false);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    FakeInput_SetKey(5, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(presses.key_pending);
    M_CheckName(presses.key, "b");
    Input_Destroy(input);
}

TEST(a_hotkey_press_is_left_out)
{
    INPUT_STATE *const input = M_CreateInput();
    HOST_INPUT_PRESSES presses = {};
    FakeInput_SetKey(69, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(!presses.key_pending);
    FakeInput_SetKey(4, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(presses.key_pending);
    M_CheckName(presses.key, "a");
    FakeInput_SetKey(4, false);
    FakeInput_SetKey(69, false);
    Input_Destroy(input);
}

TEST(keyboard_and_pad_snapshots_are_independent)
{
    INPUT_STATE *const input = M_CreateInput();
    HOST_INPUT_PRESSES presses = {};
    FakeInput_Connect(1, INPUT_DEVICE_GAMEPAD, "pad", "aabb");
    FakeInput_SetKey(0xe0, true);
    FakeInput_SetKey(4, true);
    FakeInput_SetButton(1, 0, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(presses.key_pending && presses.pad_pending);
    M_CheckName(presses.key, "ctrl+a");
    M_CheckName(presses.pad, "south");
    HostRequests_ClearPresses(&presses);
    CHECK(!presses.key_pending && !presses.pad_pending);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(!presses.key_pending && !presses.pad_pending);
    FakeInput_SetKey(0xe1, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(presses.key_pending && !presses.pad_pending);
    M_CheckName(presses.key, "ctrl+left_shift");
    Input_Destroy(input);
}

TEST(an_ordinary_key_replaces_a_pending_modifier_or_lock)
{
    static const int prefixes[] = { 0xe1, 0x39, 0x47, 0x53 };
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(*prefixes); i++) {
        INPUT_STATE *const input = M_CreateInput();
        HOST_INPUT_PRESSES presses = {};
        FakeInput_SetKey(prefixes[i], true);
        HostRequests_PollPresses(&presses, input, &m_Hotkeys);
        CHECK(presses.key_pending);
        CHECK_EQ_INT(presses.key.codes[presses.key.count - 1], prefixes[i]);
        FakeInput_SetKey(4, true);
        HostRequests_PollPresses(&presses, input, &m_Hotkeys);
        CHECK_EQ_INT(presses.key.codes[presses.key.count - 1], 4);
        FakeInput_SetKey(4, false);
        HostRequests_PollPresses(&presses, input, &m_Hotkeys);
        CHECK_EQ_INT(presses.key.codes[presses.key.count - 1], 4);
        HostRequests_ClearPresses(&presses);
        CHECK(!presses.key_pending);
        Input_Destroy(input);
    }
}

TEST(a_pending_ordinary_key_is_kept_when_a_modifier_follows)
{
    INPUT_STATE *const input = M_CreateInput();
    HOST_INPUT_PRESSES presses = {};
    FakeInput_SetKey(4, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    FakeInput_SetKey(4, false);
    FakeInput_SetKey(0xe1, true);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    M_CheckName(presses.key, "a");
    HostRequests_ClearPresses(&presses);
    HostRequests_PollPresses(&presses, input, &m_Hotkeys);
    CHECK(!presses.key_pending);
    Input_Destroy(input);
}

TEST(a_joystick_press_counts_and_a_key_does_not)
{
    INPUT_STATE *const input = M_CreateInput();
    FakeInput_Connect(2, INPUT_DEVICE_JOYSTICK, "stick", "ccdd");
    INPUT_BINDING press;
    FakeInput_SetKey(4, true);
    CHECK(!HostRequests_ReadPadPress(input, &press));
    FakeInput_SetButton(2, 7, true);
    CHECK(HostRequests_ReadPadPress(input, &press));
    M_CheckName(press, "joy_button_7");
    FakeInput_SetKey(4, false);
    FakeInput_Disconnect(2);
    Input_Destroy(input);
}

TEST(requests_apply_in_order_after_the_queue)
{
    INPUT_STATE *const input = M_CreateInput();
    HOST_REQUESTS requests = {};
    HostRequests_Queue(
        &requests,
        (HOST_REQUEST) {
            .type = HOST_REQUEST_UNBIND,
            .action = 0,
            .binding = M_Binding("south"),
            .player = 0,
        });
    HostRequests_Queue(
        &requests,
        (HOST_REQUEST) {
            .type = HOST_REQUEST_BIND,
            .action = 0,
            .binding = M_Binding("east"),
            .player = 0,
        });
    HostRequests_Queue(
        &requests,
        (HOST_REQUEST) {
            .type = HOST_REQUEST_UNBIND,
            .action = 1,
            .binding = M_Binding("east"),
            .player = 0,
        });
    HostRequests_Queue(
        &requests,
        (HOST_REQUEST) {
            .type = HOST_REQUEST_BIND,
            .action = 1,
            .binding = M_Binding("south"),
            .player = 0,
        });
    M_CheckBindings(input, 0, "z, south, joy_button_0");
    HostRequests_ApplyQueuedBindings(&requests, input, &m_Schema);
    CHECK_EQ_INT(requests.count, 0);
    M_CheckBindings(input, 0, "z, joy_button_0, east");
    M_CheckBindings(input, 1, "x, joy_button_1, south");
    Input_Destroy(input);
}

TEST(a_request_changes_the_bindings_of_its_player)
{
    static const INPUT_SCHEMA two = INPUT_SCHEMA_OF(GAME_INPUT, m_Actions, 2);
    INPUT_STATE *const input = Input_Create(&two, &g_HeapAllocator);
    HOST_REQUESTS requests = {};
    const HOST_REQUEST request = {
        .type = HOST_REQUEST_BIND,
        .action = 0,
        .binding = M_Binding("north"),
        .player = 1,
    };
    HostRequests_Queue(&requests, request);
    HostRequests_ApplyQueuedBindings(&requests, input, &two);
    INPUT_BINDINGS *const all = Input_GetBindings(input);
    INPUT_BINDING bindings[16];
    const size_t p1 = InputBindings_Get(all, &two, 0, 0, bindings, 16);
    CHECK(p1 > 0);
    M_CheckName(bindings[p1 - 1], "joy_button_0");
    const size_t p2 = InputBindings_Get(all, &two, 1, 0, bindings, 16);
    CHECK(p2 > 0);
    M_CheckName(bindings[p2 - 1], "north");
    Input_Destroy(input);
}

TEST(the_pad_reset_keeps_the_keyboard)
{
    INPUT_STATE *const input = M_CreateInput();
    INPUT_BINDINGS *const all = Input_GetBindings(input);
    InputBindings_Unbind(all, &m_Schema, 0, 0, M_Binding("z"));
    InputBindings_Bind(all, &m_Schema, 0, 0, M_Binding("c"));
    InputBindings_Unbind(all, &m_Schema, 0, 0, M_Binding("south"));
    InputBindings_Bind(all, &m_Schema, 0, 0, M_Binding("north"));
    HOST_REQUESTS requests = {};
    HostRequests_Queue(
        &requests, (HOST_REQUEST) { .type = HOST_REQUEST_RESET_PAD });
    HostRequests_ApplyQueuedBindings(&requests, input, &m_Schema);
    M_CheckBindings(input, 0, "south, joy_button_0, c");
    M_CheckBindings(input, 1, "east, joy_button_1, x");
    Input_Destroy(input);
}

TEST(a_tick_may_queue_more_than_sixty_four_requests)
{
    INPUT_STATE *const input = M_CreateInput();
    HOST_REQUESTS requests = {};
    HOST_REQUEST request = {
        .action = 0,
        .binding = M_Binding("west"),
        .player = 0,
    };
    for (int32_t i = 0; i < 45; i++) {
        request.type = HOST_REQUEST_BIND;
        HostRequests_Queue(&requests, request);
        request.type = HOST_REQUEST_UNBIND;
        HostRequests_Queue(&requests, request);
    }
    request.type = HOST_REQUEST_BIND;
    request.binding = M_Binding("north");
    HostRequests_Queue(&requests, request);
    CHECK_EQ_INT(requests.count, 91);
    HostRequests_ApplyQueuedBindings(&requests, input, &m_Schema);
    M_CheckBindings(input, 0, "z, south, joy_button_0, north");
    Input_Destroy(input);
}

TEST(a_full_queue_drops_further_requests)
{
    HOST_REQUESTS requests = {};
    for (int32_t i = 0; i < HOST_REQUEST_COUNT + 3; i++) {
        HostRequests_Queue(
            &requests, (HOST_REQUEST) { .type = HOST_REQUEST_RESET_PAD });
    }
    CHECK_EQ_INT(requests.count, HOST_REQUEST_COUNT);
}
