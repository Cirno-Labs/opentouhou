#include "th07/scenes/options.h"

#include "th07/anm.h"
#include "th07/buttons.h"
#include "th07/menu.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 2
#define M_MENU_IDLE_FRAMES 3600
#define M_KEY_ROW_COUNT 9

typedef enum {
    M_STATE_OPTIONS,
    M_STATE_KEY_CONFIG,
} M_STATE;

// Names the steps of the states. Each state starts at M_SUB_ENTER.
typedef enum {
    M_SUB_ENTER,
    M_SUB_MENU,
} M_SUB_STATE;

typedef struct {
    bool bound;
    INPUT_BINDING binding;
} M_PAD_BUTTON;

// Holds the rows of the pad button configuration, in the original's order:
// shoot, bomb, focus, skip, menu, up, down, left, right.
typedef struct {
    M_PAD_BUTTON buttons[M_KEY_ROW_COUNT];
} M_MAPPING;

typedef struct {
    M_STATE state;
    M_SUB_STATE sub_state;
    int32_t cursor;
    int32_t prev_cursor;
    int32_t input_lockout;
    int32_t menu_idle_frames;
    M_MAPPING mapping;
    // Holds the rows that the bindings had when the screen opened or when
    // the defaults were chosen, and whether they were.
    M_MAPPING committed;
    bool reset_pad;
    // Holds the window mode that the options show: 0 for fullscreen, 1 for
    // windowed.
    int32_t pending_windowed;
} M_OPTIONS;

// Runs one page of the options.
typedef struct {
    // Shows the page on its first frame, at M_SUB_ENTER, before update.
    void (*begin)(M_OPTIONS *options);
    // Moves the cursor and takes the choice each frame.
    CHAIN_STATUS (*update)(M_OPTIONS *options);
} M_PAGE_STRATEGY;

static const BUTTONS_ACTION m_KeyActions[M_KEY_ROW_COUNT] = {
    BUTTONS_ACTION_shoot, BUTTONS_ACTION_bomb, BUTTONS_ACTION_focus,
    BUTTONS_ACTION_skip,  BUTTONS_ACTION_menu, BUTTONS_ACTION_up,
    BUTTONS_ACTION_down,  BUTTONS_ACTION_left, BUTTONS_ACTION_right,
};

// Names the gamepad buttons that the configuration assigns, so that it
// shows each as a number, as the original shows its pad's button numbers.
// The default buttons come first, in the order of the original's default
// numbers: shoot 0, bomb 1, focus 2, skip 3, menu 4.
static const char *const m_GamepadButtons[] = {
    "south",
    "east",
    "west",
    "north",
    "start",
    "left_shoulder",
    "right_shoulder",
    "back",
    "guide",
    "left_stick_press",
    "right_stick_press",
};

static const STRING m_OptionsHelp[] = {
    STRING_HELP_OPTION_PLAYER,      STRING_HELP_OPTION_GRAPHIC,
    STRING_HELP_OPTION_BGM,         STRING_HELP_OPTION_SOUND,
    STRING_HELP_OPTION_WINDOW_MODE, STRING_HELP_OPTION_SLOW_MODE,
    STRING_HELP_OPTION_RESET,       STRING_HELP_OPTION_KEY_CONFIG,
    STRING_HELP_OPTION_QUIT,
};

static const STRING m_KeyConfigHelp[] = {
    STRING_HELP_KEY_SHOT,     STRING_HELP_KEY_BOMB,  STRING_HELP_KEY_SLOW,
    STRING_HELP_KEY_SKIP,     STRING_HELP_KEY_PAUSE, STRING_HELP_KEY_UP,
    STRING_HELP_KEY_DOWN,     STRING_HELP_KEY_LEFT,  STRING_HELP_KEY_RIGHT,
    STRING_HELP_KEY_SHOTSLOW, STRING_HELP_KEY_RESET, STRING_HELP_KEY_QUIT,
};

static M_OPTIONS m_Options;

static void M_SetState(M_OPTIONS *const options, const M_STATE state)
{
    options->state = state;
    options->sub_state = M_SUB_ENTER;
    options->input_lockout = 0;
    options->menu_idle_frames = 0;
}

static CHAIN_STATUS M_Count(M_OPTIONS *const options)
{
    options->menu_idle_frames++;
    options->input_lockout++;
    return CHAIN_CONTINUE;
}

static void M_ShowHelp(M_OPTIONS *const options)
{
    if (options->prev_cursor != options->cursor) {
        Menu_ShowHelp(options->cursor);
    }
    options->prev_cursor = options->cursor;
}

static void M_CycleSetting(
    int32_t *const value, const int32_t count, const int32_t step)
{
    *value += step;
    if (*value < 0) {
        *value = count - 1;
    } else if (*value >= count) {
        *value = 0;
    }
}

static void M_ToggleSetting(bool *const value)
{
    *value = !*value;
}

// Changes the option at the cursor by step. Returns whether the row has a
// choice.
static bool M_ChangeOption(M_OPTIONS *const options, const int32_t step)
{
    SETTINGS settings = *g_Settings;
    switch (options->cursor) {
    case 0:
        M_CycleSetting(&settings.lives, 5, step);
        break;
    case 1:
        M_CycleSetting(&settings.color, 2, step);
        break;
    case 2:
        Sound_StopMusic();
        M_CycleSetting(&settings.music, 3, step);
        Settings_Set(&settings);
        Sound_PlayMusic(MENU_MUSIC);
        break;
    case 3:
        M_ToggleSetting(&settings.sound);
        break;
    case 4:
        M_CycleSetting(&options->pending_windowed, 2, step);
        break;
    case 5:
        M_ToggleSetting(&settings.slowdown);
        break;
    default:
        return false;
    }
    Settings_Set(&settings);
    return true;
}

// Puts back the settings of the reset row.
static void M_ResetSettings(void)
{
    SETTINGS settings = *g_Settings;
    settings.lives = 2;
    settings.bombs = 3;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.sound = true;
    settings.slowdown = false;
    Settings_Set(&settings);
}

static CHAIN_STATUS M_LeaveOptions(M_OPTIONS *const options)
{
    Menu_SetReturn(MENU_RETURN_MENU, 6);
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    // The original restarts to change the window mode. the SDL host changes
    // it after the tick instead.
    if (options->pending_windowed != (Host_IsFullscreen() ? 0 : 1)) {
        Host_RequestFullscreen(options->pending_windowed == 0);
    }
    // The original restarts for a new color depth too.
    Result_Log(
        Gfx_SetScreen16Bit(g_Settings->color == SETTINGS_COLOR_16),
        LOG_LEVEL_WARNING);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static void M_OptionsBegin(M_OPTIONS *const options)
{
    if (options->input_lockout == 0) {
        Menu_Interrupt(3);
        Menu_ShowChoice(9, 9, options->cursor);
        options->prev_cursor = -1;
    }
    Menu_RenderHelp(m_OptionsHelp, ARRAY_SIZE(m_OptionsHelp));
}

static CHAIN_STATUS M_OptionsUpdate(M_OPTIONS *const options)
{
    if (Menu_MoveCursor(&options->cursor, 9) != 0) {
        Menu_ShowChoice(9, 9, options->cursor);
    }
    M_ShowHelp(options);
    Menu_ShowChoice(0x12, 5, g_Settings->lives);
    Menu_ShowChoice(0x17, 2, g_Settings->color);
    Menu_ShowChoice(0x19, 3, g_Settings->music);
    Menu_ShowChoice(0x1c, 2, g_Settings->sound ? 1 : 0);
    Menu_ShowChoice(0x1e, 2, options->pending_windowed);
    Menu_ShowChoice(0x20, 2, g_Settings->slowdown ? 1 : 0);
    if (options->input_lockout < 4) {
        return M_Count(options);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left) && M_ChangeOption(options, -1)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right) && M_ChangeOption(options, 1)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (g_Buttons->word != 0) {
        options->menu_idle_frames = 0;
    }
    if (options->menu_idle_frames >= M_MENU_IDLE_FRAMES) {
        return M_LeaveOptions(options);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        switch (options->cursor) {
        case 6:
            M_ResetSettings();
            Sound_PlayEffect(SOUND_EFFECT_OK);
            break;
        case 7:
            options->cursor = 0;
            M_SetState(options, M_STATE_KEY_CONFIG);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            return CHAIN_CONTINUE;
        case 8:
            return M_LeaveOptions(options);
        default:
            break;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (options->cursor == 8) {
            return M_LeaveOptions(options);
        }
        Menu_SetSprite(Menu_GetSprite(options->cursor + 9), 1);
        options->cursor = 8;
        Menu_SetSprite(Menu_GetSprite(options->cursor + 9), 0);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    return M_Count(options);
}

// Returns the number that the configuration shows for a pad button, from
// 0 to 99, or -1 for a binding that it cannot show.
static int32_t M_PadNumber(const INPUT_BINDING binding)
{
    if (binding.device == INPUT_DEVICE_KEYBOARD || binding.count != 1) {
        return -1;
    }
    char name[INPUT_BINDING_NAME_SIZE];
    Input_BindingName(binding, name);
    int32_t number;
    char extra;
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

// Tells whether two rows show the same button: the original has one pad,
// so a gamepad and a joystick button of one number are the same.
static bool M_SameButton(
    const M_PAD_BUTTON *const a, const M_PAD_BUTTON *const b)
{
    return a->bound == b->bound
        && (!a->bound || M_PadNumber(a->binding) == M_PadNumber(b->binding));
}

static M_PAD_BUTTON M_FirstPadButton(
    const INPUT_BINDING *const bindings, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (M_PadNumber(bindings[i]) >= 0) {
            return (M_PAD_BUTTON) { true, bindings[i] };
        }
    }
    return (M_PAD_BUTTON) {};
}

static M_MAPPING M_CurrentMapping(void)
{
    M_MAPPING mapping = {};
    for (size_t row = 0; row < M_KEY_ROW_COUNT; row++) {
        INPUT_BINDING bindings[16];
        size_t count = Host_GetBindings(
            0, m_KeyActions[row], bindings, ARRAY_SIZE(bindings));
        if (count > ARRAY_SIZE(bindings)) {
            count = ARRAY_SIZE(bindings);
        }
        mapping.buttons[row] = M_FirstPadButton(bindings, count);
    }
    return mapping;
}

// Returns the rows of the default bindings of g_InputSchema: the gamepad's
// first button, or else the joystick's.
static M_MAPPING M_DefaultMapping(void)
{
    M_MAPPING mapping = {};
    for (size_t row = 0; row < M_KEY_ROW_COUNT; row++) {
        const INPUT_ACTION *const entry =
            &g_InputSchema.actions[m_KeyActions[row]];
        INPUT_BINDING bindings[16];
        size_t count = 0;
        const INPUT_DEVICE devices[] = {
            INPUT_DEVICE_GAMEPAD,
            INPUT_DEVICE_JOYSTICK,
        };
        for (size_t d = 0; d < ARRAY_SIZE(devices); d++) {
            const char *names = entry->defaults[devices[d]];
            while (names != nullptr && *names != 0 && count < 16) {
                const char *const end = strchr(names, ',');
                const size_t length =
                    end != nullptr ? (size_t)(end - names) : strlen(names);
                char name[INPUT_BINDING_NAME_SIZE] = {};
                memcpy(
                    name, names,
                    length < sizeof(name) - 1 ? length : sizeof(name) - 1);
                if (Input_BindingFromName(name, &bindings[count])) {
                    count++;
                }
                names = end != nullptr ? end + 1 : nullptr;
                while (names != nullptr && *names == ' ') {
                    names++;
                }
            }
        }
        mapping.buttons[row] = M_FirstPadButton(bindings, count);
    }
    return mapping;
}

// Gives every row that shows button the replacement, as the original's
// ReassignButton does. Unlike th06's, it spares no row.
static void M_ReassignButton(
    M_OPTIONS *const options, const M_PAD_BUTTON *const button,
    const M_PAD_BUTTON replacement)
{
    for (int32_t i = 0; i < M_KEY_ROW_COUNT; i++) {
        if (M_SameButton(&options->mapping.buttons[i], button)) {
            options->mapping.buttons[i] = replacement;
        }
    }
}

// Asks the SDL host for the bindings that make the rows true: the pad defaults
// first when they were chosen, then each row that changed.
static void M_CommitMapping(const M_OPTIONS *const options)
{
    if (options->reset_pad) {
        Host_RequestResetPadBindings();
    }
    for (size_t i = 0; i < M_KEY_ROW_COUNT; i++) {
        const M_PAD_BUTTON *const before = &options->committed.buttons[i];
        const M_PAD_BUTTON *const after = &options->mapping.buttons[i];
        if (M_SameButton(before, after)) {
            continue;
        }
        if (before->bound) {
            Host_RequestUnbind(0, m_KeyActions[i], before->binding);
        }
        if (after->bound) {
            Host_RequestBind(0, m_KeyActions[i], after->binding);
        }
    }
}

// Shows a row's button as two digits on vm and the sprite after it, or
// hides both when the row has none.
static void M_ShowButtonDigits(ANM_VM *const vm, const M_PAD_BUTTON *button)
{
    const int32_t number = button->bound ? M_PadNumber(button->binding) : -1;
    if (number < 0) {
        vm[0].visible = false;
        vm[1].visible = false;
        return;
    }
    Menu_SetSprite(&vm[0], number / 10 * 2);
    Menu_SetSprite(&vm[1], number % 10 * 2);
    vm[0].visible = true;
    vm[1].visible = true;
}

static void M_ShowMapping(M_OPTIONS *const options)
{
    for (int32_t i = 0; i < M_KEY_ROW_COUNT; i++) {
        M_ShowButtonDigits(
            Menu_GetSprite(0x2f + i * 2), &options->mapping.buttons[i]);
    }
}

static CHAIN_STATUS M_LeaveKeyConfig(M_OPTIONS *const options)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    M_SetState(options, M_STATE_OPTIONS);
    M_CommitMapping(options);
    options->cursor = 7;
    return CHAIN_CONTINUE;
}

static void M_KeyConfigBegin(M_OPTIONS *const options)
{
    if (options->input_lockout == 0) {
        Menu_Interrupt(4);
        Menu_ShowChoice(0x23, 12, options->cursor);
        // The original also unbinds the pad's up and down while the
        // screen is open, so that they move the cursor only.
        options->mapping = M_CurrentMapping();
        options->committed = options->mapping;
        options->reset_pad = false;
        M_ShowMapping(options);
        options->prev_cursor = -1;
    }
    Menu_RenderHelp(m_KeyConfigHelp, ARRAY_SIZE(m_KeyConfigHelp));
}

static CHAIN_STATUS M_KeyConfigUpdate(M_OPTIONS *const options)
{
    if (Menu_MoveCursor(&options->cursor, 12) != 0) {
        Menu_ShowChoice(0x23, 12, options->cursor);
    }
    M_ShowHelp(options);
    M_ShowMapping(options);
    Menu_ShowChoice(0x41, 2, g_Settings->shoot_focuses ? 1 : 0);
    // the SDL host reports a press once, as the original assigns a held
    // button once.
    INPUT_BINDING pressed;
    if (Host_GetPadPress(&pressed) && M_PadNumber(pressed) >= 0
        && options->cursor < M_KEY_ROW_COUNT) {
        M_PAD_BUTTON *const row = &options->mapping.buttons[options->cursor];
        const M_PAD_BUTTON button = { true, pressed };
        M_ReassignButton(options, &button, *row);
        *row = button;
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    // Left and right in one calc toggle twice.
    if (options->cursor == 9) {
        SETTINGS settings = *g_Settings;
        if (Buttons_IsPressed(BUTTONS_MASK_left)) {
            M_ToggleSetting(&settings.shoot_focuses);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_right)) {
            M_ToggleSetting(&settings.shoot_focuses);
        }
        Settings_Set(&settings);
    }
    if (g_Buttons->word != 0) {
        options->menu_idle_frames = 0;
    }
    if (options->menu_idle_frames >= M_MENU_IDLE_FRAMES) {
        return M_LeaveKeyConfig(options);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (options->cursor == 10) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
            options->mapping = M_DefaultMapping();
            options->committed = options->mapping;
            options->reset_pad = true;
            SETTINGS settings = *g_Settings;
            settings.shoot_focuses = true;
            Settings_Set(&settings);
        } else if (options->cursor == 11) {
            return M_LeaveKeyConfig(options);
        }
    }
    return M_Count(options);
}

static const M_PAGE_STRATEGY m_OptionsPage = {
    .begin = M_OptionsBegin,
    .update = M_OptionsUpdate,
};

static const M_PAGE_STRATEGY m_KeyConfigPage = {
    .begin = M_KeyConfigBegin,
    .update = M_KeyConfigUpdate,
};

static const M_PAGE_STRATEGY *const m_Pages[] = {
    [M_STATE_OPTIONS] = &m_OptionsPage,
    [M_STATE_KEY_CONFIG] = &m_KeyConfigPage,
};

static CHAIN_STATUS M_Update(void)
{
    M_OPTIONS *const options = &m_Options;
    const M_PAGE_STRATEGY *const page = m_Pages[options->state];
    if (options->sub_state == M_SUB_ENTER) {
        options->sub_state = M_SUB_MENU;
        page->begin(options);
    }
    return page->update(options);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Options, 0, sizeof(m_Options));
    M_SetState(&m_Options, M_STATE_OPTIONS);
    m_Options.pending_windowed = Host_IsFullscreen() ? 0 : 1;
    return OK;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
