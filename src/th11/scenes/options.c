#include "th11/scenes/options.h"

#include "th11/anm.h"
#include "th11/buttons.h"
#include "th11/menu.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/input/names.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 6

#define M_OPTIONS_SCRIPT 1
#define M_KEYS_SCRIPT 2
#define M_BGM_DIGITS_CHILD 29
#define M_BGM_LIT_DIGITS_CHILD 33
#define M_SE_DIGITS_CHILD 37
#define M_SE_LIT_DIGITS_CHILD 41
#define M_KEY_DIGITS_CHILD 59
#define M_KEY_LIT_DIGITS_CHILD 69
#define M_DIGIT_SPRITE 42
#define M_LIT_DIGIT_SPRITE 52

#define M_ENTRY_OPENED 0x11
#define M_ENTRY_SHOWN 7
#define M_CHOSEN 6
#define M_RESTART 3

#define M_SE_PREVIEW 4
#define M_SE_OK 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12

#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 10
#define M_PREVIEW_CALCS 60
#define M_VOLUME_STEP 5
#define M_VOLUME_MAX 100
#define M_BGM_DEFAULT 100
#define M_SE_DEFAULT 80

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_ACTIVE = 2,
    M_PHASE_LEAVE = 4,
} M_PHASE;

typedef enum {
    M_ROW_BGM_VOLUME,
    M_ROW_SE_VOLUME,
    M_ROW_KEY_CONFIG,
    M_ROW_DEFAULTS,
    M_ROW_QUIT,
    M_ROW_COUNT,
} M_ROW;

typedef enum {
    M_KEY_ROW_DEFAULTS = 5,
    M_KEY_ROW_QUIT = 6,
    M_KEY_ROW_COUNT = 7,
} M_KEY_ROW;

#define M_BUTTON_COUNT 5
#define M_POLLED_BUTTONS 31

typedef struct {
    int32_t buttons[M_BUTTON_COUNT];
} M_MAPPING;

typedef struct {
    M_MAPPING mapping;
    M_MAPPING committed;
} M_OPTIONS;

static const BUTTONS_ACTION m_KeyActions[M_BUTTON_COUNT] = {
    BUTTONS_ACTION_shoot, BUTTONS_ACTION_bomb, BUTTONS_ACTION_focus,
    BUTTONS_ACTION_menu,  BUTTONS_ACTION_skip,
};

static const char *const m_GamepadButtons[] = {
    "south",
    "east",
    "west",
    "start",
    "north",
    "left_shoulder",
    "right_shoulder",
    "back",
    "guide",
    "left_stick_press",
    "right_stick_press",
};

static M_OPTIONS m_Options;

static bool M_AtInterval(const int32_t interval)
{
    const FRAME_TIMER *const timer = &g_Menu->timer;
    return timer->current != timer->previous && timer->current % interval == 0;
}

static void M_SetSprite(
    const int32_t script, const int32_t child, const int32_t sprite)
{
    ANM_VM *const vm = Menu_FindChild(script, child);
    if (vm != nullptr) {
        Anm_SetSprite(vm, sprite);
    }
}

static void M_Show(const int32_t script, const int32_t child, const bool shown)
{
    ANM_VM *const vm = Menu_FindChild(script, child);
    if (vm != nullptr) {
        vm->shown = shown;
    }
}

static void M_ShowVolume(
    const int32_t child, const int32_t sprite, const int32_t volume)
{
    M_SetSprite(M_OPTIONS_SCRIPT, child, volume / 100 + sprite);
    M_SetSprite(M_OPTIONS_SCRIPT, child + 1, volume / 10 % 10 + sprite);
    M_SetSprite(M_OPTIONS_SCRIPT, child + 2, volume % 10 + sprite);
    M_Show(M_OPTIONS_SCRIPT, child, volume >= 100);
    M_Show(M_OPTIONS_SCRIPT, child + 1, volume >= 10);
}

static void M_ShowVolumes(void)
{
    const int32_t bgm = g_Settings->bgm_volume;
    const int32_t se = g_Settings->se_volume;
    M_ShowVolume(M_BGM_DIGITS_CHILD, M_DIGIT_SPRITE, bgm);
    M_ShowVolume(M_BGM_LIT_DIGITS_CHILD, M_LIT_DIGIT_SPRITE, bgm);
    M_ShowVolume(M_SE_DIGITS_CHILD, M_DIGIT_SPRITE, se);
    M_ShowVolume(M_SE_LIT_DIGITS_CHILD, M_LIT_DIGIT_SPRITE, se);
}

static void M_SetVolumes(const int32_t bgm, const int32_t se)
{
    SETTINGS settings = *g_Settings;
    settings.bgm_volume = bgm;
    settings.se_volume = se;
    Settings_Set(&settings);
    Sound_RefreshMusicVolume();
    M_ShowVolumes();
}

static int32_t M_Lower(const int32_t volume)
{
    return volume < M_VOLUME_STEP ? 0 : volume - M_VOLUME_STEP;
}

static int32_t M_Raise(const int32_t volume)
{
    const int32_t raised = volume + M_VOLUME_STEP;
    return raised > M_VOLUME_MAX ? M_VOLUME_MAX : raised;
}

static void M_ShowRow(const int32_t script)
{
    Menu_InterruptNow(script, M_RESTART);
    Menu_Interrupt(
        script,
        (int16_t)(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                  + M_ENTRY_SHOWN));
}

static void M_Leave(const int32_t sound)
{
    Menu_Interrupt(M_OPTIONS_SCRIPT, M_CHOSEN);
    Sound_PlayEffect(sound);
    Menu_SetPhase(M_PHASE_LEAVE);
}

static void M_StepRow(const int32_t delta)
{
    const int32_t bgm = g_Settings->bgm_volume;
    const int32_t se = g_Settings->se_volume;
    switch ((M_ROW)g_Menu->cursors[MENU_CURSOR_PRIMARY].selection) {
    case M_ROW_BGM_VOLUME:
        M_SetVolumes(delta < 0 ? M_Lower(bgm) : M_Raise(bgm), se);
        break;
    case M_ROW_SE_VOLUME:
        M_SetVolumes(bgm, delta < 0 ? M_Lower(se) : M_Raise(se));
        break;
    default:
        break;
    }
}

static void M_ChangeRow(void)
{
    if (g_Menu->cursors[MENU_CURSOR_PRIMARY].selection == M_ROW_SE_VOLUME
        && M_AtInterval(M_PREVIEW_CALCS)) {
        Sound_PlayEffect(M_SE_PREVIEW);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        M_StepRow(-1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        M_StepRow(1);
    }
}

static void M_ChooseRow(void)
{
    switch ((M_ROW)g_Menu->cursors[MENU_CURSOR_PRIMARY].selection) {
    case M_ROW_QUIT:
        M_Leave(M_SE_CANCEL);
        break;
    case M_ROW_DEFAULTS: {
        SETTINGS settings = *g_Settings;
        settings.bgm_volume = M_BGM_DEFAULT;
        settings.se_volume = M_SE_DEFAULT;
        settings.hints = SETTINGS_HINTS_OFF;
        Settings_Set(&settings);
        Sound_RefreshMusicVolume();
        M_ShowVolumes();
        Sound_PlayEffect(M_SE_OK);
        break;
    }
    case M_ROW_KEY_CONFIG:
        M_Leave(M_SE_OK);
        break;
    default:
        break;
    }
}

static bool M_MoveCursor(void)
{
    const int32_t previous = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
    }
    return previous != g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
}

static void M_UpdateOptions(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(MENU_CURSOR_PRIMARY, M_ROW_COUNT);
        Menu_Select(MENU_CURSOR_PRIMARY, M_ROW_BGM_VOLUME);
        Menu_Spawn(M_OPTIONS_SCRIPT);
        Sound_RefreshMusicVolume();
        M_ShowVolumes();
        Menu_SetPhase(M_PHASE_OPEN);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_ACTIVE);
            Menu_InterruptNow(M_OPTIONS_SCRIPT, M_RESTART);
            Menu_Interrupt(
                M_OPTIONS_SCRIPT,
                (int16_t)(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                          + M_ENTRY_OPENED));
        }
        break;
    case M_PHASE_ACTIVE:
        if (M_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowRow(M_OPTIONS_SCRIPT);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            if (g_Menu->cursors[MENU_CURSOR_PRIMARY].selection == M_ROW_QUIT) {
                M_Leave(M_SE_CANCEL);
            } else {
                Sound_PlayEffect(M_SE_CANCEL);
                Menu_Select(MENU_CURSOR_PRIMARY, M_ROW_QUIT);
                M_ShowRow(M_OPTIONS_SCRIPT);
            }
            break;
        }
        M_ChangeRow();
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_ChooseRow();
        }
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current < M_LEAVE_CALCS) {
            break;
        }
        if (g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
            == M_ROW_KEY_CONFIG) {
            Menu_SetScreen(MENU_SCREEN_KEY_CONFIG);
            Menu_Push(MENU_CURSOR_PRIMARY);
        } else if (
            g_Menu->cursors[MENU_CURSOR_PRIMARY].selection == M_ROW_QUIT) {
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
}

static int32_t M_PadNumber(const INPUT_BINDING binding)
{
    if (binding.device == INPUT_DEVICE_KEYBOARD || binding.count != 1) {
        return -1;
    }
    char name[INPUT_BINDING_NAME_SIZE];
    Input_BindingName(binding, name);
    int32_t number = 0;
    char extra = 0;
    if (sscanf(name, "joy_button_%d%c", &number, &extra) == 1) {
        return number <= 99 ? number : -1;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_GamepadButtons); i++) {
        if (strcmp(name, m_GamepadButtons[i]) == 0) {
            return (int32_t)i;
        }
    }
    return -1;
}

static INPUT_BINDING M_JoystickButton(const int32_t number)
{
    return (INPUT_BINDING) {
        .device = INPUT_DEVICE_JOYSTICK,
        .count = 1,
        .codes = { Input_JoyButton(number) },
    };
}

static bool M_GamepadButton(const int32_t number, INPUT_BINDING *const out)
{
    return (size_t)number < ARRAY_SIZE(m_GamepadButtons)
        && Input_BindingFromName(m_GamepadButtons[number], out);
}

static INPUT_BINDING *M_GetBindings(const size_t action, size_t *const count)
{
    *count = Host_GetBindings(0, action, nullptr, 0);
    INPUT_BINDING *const bindings = Mem_AllocArr(*count, sizeof(*bindings));
    Host_GetBindings(0, action, bindings, *count);
    return bindings;
}

static M_MAPPING M_CurrentMapping(void)
{
    M_MAPPING mapping;
    for (size_t row = 0; row < M_BUTTON_COUNT; row++) {
        mapping.buttons[row] = -1;
        size_t count;
        INPUT_BINDING *const bindings =
            M_GetBindings(m_KeyActions[row], &count);
        for (size_t i = 0; i < count; i++) {
            const int32_t number = M_PadNumber(bindings[i]);
            if (number >= 0) {
                mapping.buttons[row] = number;
                break;
            }
        }
        Mem_Free(bindings);
    }
    return mapping;
}

static void M_CommitMapping(void)
{
    for (size_t row = 0; row < M_BUTTON_COUNT; row++) {
        const int32_t number = m_Options.mapping.buttons[row];
        if (m_Options.committed.buttons[row] == number) {
            continue;
        }
        size_t count;
        INPUT_BINDING *const bindings =
            M_GetBindings(m_KeyActions[row], &count);
        for (size_t i = 0; i < count; i++) {
            if (M_PadNumber(bindings[i]) >= 0) {
                Host_RequestUnbind(0, m_KeyActions[row], bindings[i]);
            }
        }
        Mem_Free(bindings);
        if (number < 0) {
            continue;
        }
        Host_RequestBind(0, m_KeyActions[row], M_JoystickButton(number));
        INPUT_BINDING gamepad;
        if (M_GamepadButton(number, &gamepad)) {
            Host_RequestBind(0, m_KeyActions[row], gamepad);
        }
    }
}

static void M_ShowButton(const int32_t child, const int32_t number)
{
    M_Show(M_KEYS_SCRIPT, child, number >= 0);
    M_Show(M_KEYS_SCRIPT, child + 1, number >= 0);
    if (number >= 0) {
        M_SetSprite(M_KEYS_SCRIPT, child, number / 10 + M_DIGIT_SPRITE);
        M_SetSprite(M_KEYS_SCRIPT, child + 1, number % 10 + M_DIGIT_SPRITE);
    }
}

static void M_ShowMapping(void)
{
    for (int32_t i = 0; i < M_BUTTON_COUNT; i++) {
        const int32_t button = m_Options.mapping.buttons[i];
        M_ShowButton(M_KEY_DIGITS_CHILD + i * 2, button);
        M_ShowButton(M_KEY_LIT_DIGITS_CHILD + i * 2, button);
    }
}

static void M_RevertMapping(void)
{
    m_Options.mapping = m_Options.committed;
    M_ShowMapping();
}

static void M_AssignButton(const int32_t button)
{
    const int32_t selection = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    int32_t *const row = &m_Options.mapping.buttons[selection];
    if (*row == button) {
        return;
    }
    for (int32_t i = 0; i < M_BUTTON_COUNT; i++) {
        int32_t *const other = &m_Options.mapping.buttons[i];
        if (other != row && *other == button) {
            *other = *row;
        }
    }
    *row = button;
    M_ShowMapping();
    Sound_PlayEffect(M_SE_OK);
}

// Returns the lowest button number that the pad holds, or -1.
// A number stands for the joystick button of that number. It also stands
// for the gamepad button at that place in m_GamepadButtons.
static int32_t M_FindHeldButton(void)
{
    for (int32_t number = 0; number < M_POLLED_BUTTONS; number++) {
        INPUT_BINDING gamepad;
        if (Host_IsPadButtonHeld(0, M_JoystickButton(number))
            || (M_GamepadButton(number, &gamepad)
                && Host_IsPadButtonHeld(0, gamepad))) {
            return number;
        }
    }
    return -1;
}

static void M_LeaveKeys(void)
{
    Sound_PlayEffect(M_SE_CANCEL);
    Menu_Interrupt(M_KEYS_SCRIPT, M_CHOSEN);
    Menu_SetPhase(M_PHASE_LEAVE);
}

static void M_UpdateKeysMenu(void)
{
    if (M_MoveCursor()) {
        Sound_PlayEffect(M_SE_MOVE);
        M_ShowRow(M_KEYS_SCRIPT);
    }
    const int32_t row = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    const int32_t held = M_FindHeldButton();
    if (held >= 0 && row < M_BUTTON_COUNT) {
        M_AssignButton(held);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel) && row == M_KEY_ROW_QUIT) {
        M_RevertMapping();
        M_LeaveKeys();
        return;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return;
    }
    if (row == M_KEY_ROW_DEFAULTS) {
        M_RevertMapping();
        Sound_PlayEffect(M_SE_OK);
    } else if (row == M_KEY_ROW_QUIT) {
        M_CommitMapping();
        M_LeaveKeys();
    }
}

static void M_UpdateKeys(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(MENU_CURSOR_PRIMARY, M_KEY_ROW_COUNT);
        Menu_Select(MENU_CURSOR_PRIMARY, 0);
        Menu_Spawn(M_KEYS_SCRIPT);
        Menu_SetPhase(M_PHASE_OPEN);
        m_Options.mapping = M_CurrentMapping();
        m_Options.committed = m_Options.mapping;
        M_ShowMapping();
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_ACTIVE);
            Menu_InterruptNow(M_KEYS_SCRIPT, M_RESTART);
            Menu_Interrupt(
                M_KEYS_SCRIPT,
                (int16_t)(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                          + M_ENTRY_OPENED));
        }
        break;
    case M_PHASE_ACTIVE:
        M_UpdateKeysMenu();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            Menu_SetScreen(MENU_SCREEN_OPTIONS);
            Menu_Pop(MENU_CURSOR_PRIMARY);
        }
        break;
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Options, 0, sizeof(m_Options));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    Title_UpdateTimers();
    switch (g_Menu->screen) {
    case MENU_SCREEN_OPTIONS:
        M_UpdateOptions();
        break;
    case MENU_SCREEN_KEY_CONFIG:
        M_UpdateKeys();
        break;
    default:
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
    .calc_priority = M_CALC_PRIORITY,
};
