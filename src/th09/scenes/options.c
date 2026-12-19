#include "th09/scenes/options.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/menu.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/strings.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 2
#define M_ROW_COUNT 9
#define M_KEY_CONFIG_ROW_COUNT 10
#define M_MAPPING_ROW_COUNT 9
#define M_SHOWN_ROW_COUNT 5
#define M_VOLUME_STEP 4
// A volume row plays its preview sound effect every this many calcs.
#define M_VOLUME_PREVIEW_FRAMES 50
#define M_VOLUME_PREVIEW_SOUND SOUND_EFFECT_UNUSED_29
// The title menu's entry that the options go back to.
#define M_OPTION_ENTRY 6
#define M_LIT_COLOR COLOR_WHITE
#define M_DIM_COLOR COLOR_ARGB(0xff, 0x60, 0x60, 0x60)

// Names the rows of the options.
typedef enum {
    M_ROW_LIVES,
    M_ROW_COLOR,
    M_ROW_MUSIC,
    M_ROW_BGM_VOLUME,
    M_ROW_SE_VOLUME,
    M_ROW_WINDOW,
    M_ROW_RESET,
    M_ROW_KEY_CONFIG,
    M_ROW_QUIT,
} M_ROW;

// Names the rows of the key config. The button rows run from shoot to
// menu.
typedef enum {
    M_KEY_ROW_SIDE,
    M_KEY_ROW_DEVICE,
    M_KEY_ROW_CHARGE,
    M_KEY_ROW_SHOOT,
    M_KEY_ROW_MENU = M_KEY_ROW_SHOOT + M_SHOWN_ROW_COUNT - 1,
    M_KEY_ROW_RESET,
    M_KEY_ROW_QUIT,
} M_KEY_ROW;

// Numbers the menu's sprites that the options use.
typedef enum {
    M_SPRITE_ROWS = 0x09,
    M_SPRITE_LIVES = 0x12,
    M_SPRITE_COLOR = 0x15,
    M_SPRITE_MUSIC = 0x17,
    M_SPRITE_BGM_VOLUME = 0x1a, // hundreds, tens, ones, then the percent
    M_SPRITE_SE_VOLUME = 0x1e,
    M_SPRITE_WINDOW = 0x22,
    M_SPRITE_KEY_ROWS = 0x25,
    M_SPRITE_FOCUS_ROW = 0x2a,
    M_SPRITE_SIDE = 0x2f,
    M_SPRITE_DEVICE = 0x30,
    M_SPRITE_CHARGE = 0x31,
    M_SPRITE_KEY_DIGITS = 0x32,
} M_SPRITE;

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

// Holds a side's rows of the key config, in the original's order: shoot,
// bomb, focus, skip, menu, which it shows, then up, down, left, right,
// which a pressed button also takes from.
typedef struct {
    M_PAD_BUTTON buttons[M_MAPPING_ROW_COUNT];
} M_MAPPING;

typedef struct {
    M_STATE state;
    M_SUB_STATE sub_state;
    int32_t cursor;
    int32_t prev_cursor;
    int32_t input_lockout;
    // The side that the key config shows.
    SIDE_ID key_side;
    // By side: the rows shown, and those that the bindings had as the key
    // config opened.
    M_MAPPING mappings[2];
    M_MAPPING committed[2];
    // Holds the window mode that the options show: 0 for fullscreen, 1 for
    // windowed.
    int32_t pending_windowed;
    // Holds the color depth that the options opened with.
    int32_t saved_color;
} M_OPTIONS;

// Runs one page of the options.
typedef struct {
    // Shows the page on its first frame, at M_SUB_ENTER, before update.
    void (*begin)(M_OPTIONS *options);
    // Moves the cursor and takes the choice each frame.
    CHAIN_STATUS (*update)(M_OPTIONS *options);
} M_PAGE_STRATEGY;

static const BUTTONS_ACTION m_KeyActions[M_MAPPING_ROW_COUNT] = {
    BUTTONS_ACTION_shoot, BUTTONS_ACTION_bomb, BUTTONS_ACTION_focus,
    BUTTONS_ACTION_skip,  BUTTONS_ACTION_menu, BUTTONS_ACTION_up,
    BUTTONS_ACTION_down,  BUTTONS_ACTION_left, BUTTONS_ACTION_right,
};

// Names the gamepad buttons that the key config assigns, in the order of
// their codes, so that it shows each as a number, as the original shows its
// pad's button numbers.
static const char *const m_GamepadButtons[] = {
    "south",
    "east",
    "west",
    "north",
    "left_shoulder",
    "right_shoulder",
    "back",
    "start",
    "guide",
    "left_stick_press",
    "right_stick_press",
};

static const STRING m_OptionsHelp[M_ROW_COUNT] = {
    STRING_HELP_OPTION_PLAYER,    STRING_HELP_OPTION_GRAPHIC,
    STRING_HELP_OPTION_BGM,       STRING_HELP_OPTION_BGM_VOLUME,
    STRING_HELP_OPTION_SE_VOLUME, STRING_HELP_OPTION_WINDOW_MODE,
    STRING_HELP_OPTION_RESET,     STRING_HELP_OPTION_KEY_CONFIG,
    STRING_HELP_OPTION_QUIT,
};

static const STRING m_KeyConfigHelp[M_KEY_CONFIG_ROW_COUNT] = {
    STRING_HELP_KEY_SIDE, STRING_HELP_KEY_DEVICE, STRING_HELP_KEY_CHARGE_MODE,
    STRING_HELP_KEY_SHOT, STRING_HELP_KEY_BOMB,   STRING_HELP_KEY_SLOW,
    STRING_HELP_KEY_SKIP, STRING_HELP_KEY_PAUSE,  STRING_HELP_KEY_RESET,
    STRING_HELP_KEY_QUIT,
};

static M_OPTIONS m_Options;

static void M_SetState(M_OPTIONS *const options, const M_STATE state)
{
    options->state = state;
    options->sub_state = M_SUB_ENTER;
    options->input_lockout = 0;
}

static CHAIN_STATUS M_Count(M_OPTIONS *const options)
{
    options->input_lockout++;
    return CHAIN_CONTINUE;
}

static void M_RenderHelp(const STRING *const texts, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Menu_RenderHelpText(i, texts[i]);
    }
}

static void M_ShowHelp(M_OPTIONS *const options)
{
    if (options->prev_cursor != options->cursor) {
        Menu_ShowHelp(options->cursor);
    }
    options->prev_cursor = options->cursor;
}

// Steps value through count choices and wraps at either end. A value past
// the last steps down from where it is, as in the original.
static void M_CycleSetting(
    int32_t *const value, const int32_t count, const int32_t step)
{
    *value += step;
    if (*value < 0) {
        *value = count - 1;
    } else if (step > 0 && *value >= count) {
        *value = 0;
    }
}

static void M_SetVariant(const int32_t index, const int32_t variant)
{
    ANM_VM *const vm = Menu_GetSprite(index);
    Anm_SetSprite(vm, vm->base_sprite + variant);
}

// Shows the sprite at index opaque and visible, or transparent and hidden.
static void M_Show(const int32_t index, const bool shown)
{
    ANM_VM *const vm = Menu_GetSprite(index);
    vm->color = (vm->color & 0x00ffffffu) | (shown ? 0xff000000u : 0);
    vm->visible = shown;
}

// Shows the choices of the rows that have them.
static void M_ShowChoices(const M_OPTIONS *const options)
{
    Menu_ShowChoice(M_SPRITE_LIVES, 3, g_Settings->lives);
    Menu_ShowChoice(M_SPRITE_COLOR, 2, g_Settings->color);
    Menu_ShowChoice(M_SPRITE_MUSIC, 3, g_Settings->music);
    Menu_ShowChoice(M_SPRITE_WINDOW, 2, options->pending_windowed);
}

// Changes the choice of the row at the cursor by step, and shows it.
// Returns whether the row has a choice; the volume rows change apart.
static bool M_ChangeOption(M_OPTIONS *const options, const int32_t step)
{
    SETTINGS settings = *g_Settings;
    switch (options->cursor) {
    case M_ROW_LIVES:
        M_CycleSetting(&settings.lives, 3, step);
        Menu_ShowChoice(M_SPRITE_LIVES, 3, settings.lives);
        break;
    case M_ROW_COLOR:
        M_CycleSetting(&settings.color, 2, step);
        Menu_ShowChoice(M_SPRITE_COLOR, 2, settings.color);
        break;
    case M_ROW_MUSIC:
        Sound_StopMusic();
        M_CycleSetting(&settings.music, 2, step);
        Settings_Set(&settings);
        Menu_PlayMusic(0);
        Menu_ShowChoice(M_SPRITE_MUSIC, 3, settings.music);
        break;
    case M_ROW_WINDOW:
        M_CycleSetting(&options->pending_windowed, 2, step);
        Menu_ShowChoice(M_SPRITE_WINDOW, 2, options->pending_windowed);
        break;
    default:
        return false;
    }
    Settings_Set(&settings);
    return true;
}

// Adds step to volume, from 0 to 100.
static void M_StepVolume(int32_t *const volume, const int32_t step)
{
    *volume += step;
    if (*volume < 0) {
        *volume = 0;
    } else if (*volume > 100) {
        *volume = 100;
    }
}

// Changes the volume at the cursor by 5 on a press: by 4, then by 1. Left
// goes first, as in the original. A hold changes nothing more.
static void M_UpdateVolume(const M_OPTIONS *const options)
{
    SETTINGS settings = *g_Settings;
    int32_t *volume = nullptr;
    if (options->cursor == M_ROW_BGM_VOLUME) {
        volume = &settings.bgm_volume;
    } else if (options->cursor == M_ROW_SE_VOLUME) {
        volume = &settings.se_volume;
    } else {
        return;
    }
    const int32_t steps[] = { M_VOLUME_STEP, 1 };
    for (size_t i = 0; i < ARRAY_SIZE(steps); i++) {
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_left)) {
            M_StepVolume(volume, -steps[i]);
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_right)) {
            M_StepVolume(volume, steps[i]);
        }
    }
    Settings_Set(&settings);
}

// Shows the hundreds and the tens of volume from first, hiding a leading
// zero.
static void M_ShowLeadingDigits(const int32_t first, const int32_t volume)
{
    if (volume >= 100) {
        M_SetVariant(first, 0);
    }
    M_Show(first, volume >= 100);
    if (volume >= 10) {
        M_SetVariant(first + 1, volume / 10 % 10 * 2);
    }
    M_Show(first + 1, volume >= 10);
}

// Shows the volumes. The original sets neither the ones nor the percent of
// the sound effect volume.
static void M_ShowVolumes(void)
{
    M_ShowLeadingDigits(M_SPRITE_BGM_VOLUME, g_Settings->bgm_volume);
    M_SetVariant(M_SPRITE_BGM_VOLUME + 2, g_Settings->bgm_volume % 10 * 2);
    M_SetVariant(M_SPRITE_BGM_VOLUME + 3, 0);
    M_ShowLeadingDigits(M_SPRITE_SE_VOLUME, g_Settings->se_volume);
}

// Puts back the settings of the reset row, and shows the choices.
static void M_ResetSettings(const M_OPTIONS *const options)
{
    SETTINGS settings = *g_Settings;
    settings.lives = 0;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.sound = true;
    Settings_Set(&settings);
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_ShowChoices(options);
}

static CHAIN_STATUS M_LeaveOptions(M_OPTIONS *const options)
{
    Menu_SetReturn(MENU_RETURN_MENU_NOW, M_OPTION_ENTRY);
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    // The original restarts for a new window mode or color depth. The SDL
    // host changes the window after the tick instead.
    if (options->pending_windowed != (Host_IsFullscreen() ? 0 : 1)) {
        Host_RequestFullscreen(options->pending_windowed == 0);
    }
    if (g_Settings->color != options->saved_color) {
        Result_Log(
            Gfx_SetScreen16Bit(g_Settings->color == SETTINGS_COLOR_16),
            LOG_LEVEL_WARNING);
    }
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static void M_OptionsBegin(M_OPTIONS *const options)
{
    if (options->input_lockout == 0) {
        Menu_Interrupt(3);
        Menu_StepSprites();
        options->prev_cursor = -1;
        Menu_ShowChoice(M_SPRITE_ROWS, M_ROW_COUNT, options->cursor);
    }
    M_RenderHelp(m_OptionsHelp, ARRAY_SIZE(m_OptionsHelp));
}

static CHAIN_STATUS M_OptionsUpdate(M_OPTIONS *const options)
{
    M_ShowVolumes();
    if (Menu_MoveCursor(&options->cursor, M_ROW_COUNT) != 0) {
        Menu_ShowChoice(M_SPRITE_ROWS, M_ROW_COUNT, options->cursor);
    }
    M_ShowHelp(options);
    if (options->input_lockout < 4) {
        return M_Count(options);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_left)
        && M_ChangeOption(options, -1)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    M_UpdateVolume(options);
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_right)
        && M_ChangeOption(options, 1)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    const bool volume_row = options->cursor == M_ROW_BGM_VOLUME
        || options->cursor == M_ROW_SE_VOLUME;
    if (volume_row && options->input_lockout % M_VOLUME_PREVIEW_FRAMES == 0) {
        Sound_PlayEffect(M_VOLUME_PREVIEW_SOUND);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        switch (options->cursor) {
        case M_ROW_RESET:
            M_ResetSettings(options);
            break;
        case M_ROW_KEY_CONFIG:
            options->cursor = 0;
            M_SetState(options, M_STATE_KEY_CONFIG);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            return CHAIN_CONTINUE;
        case M_ROW_QUIT:
            return M_LeaveOptions(options);
        default:
            break;
        }
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        if (options->cursor == M_ROW_QUIT) {
            return M_LeaveOptions(options);
        }
        M_SetVariant(M_SPRITE_ROWS + options->cursor, 1);
        options->cursor = M_ROW_QUIT;
        M_SetVariant(M_SPRITE_ROWS + options->cursor, 0);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    return M_Count(options);
}

// Returns the number that the key config shows for a pad button, from 0 to
// 99, or -1 for a binding that it cannot show.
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

static M_MAPPING M_CurrentMapping(const SIDE_ID side)
{
    M_MAPPING mapping = {};
    for (size_t row = 0; row < M_MAPPING_ROW_COUNT; row++) {
        INPUT_BINDING bindings[16];
        const size_t count = Host_GetBindings(
            side, m_KeyActions[row], bindings, ARRAY_SIZE(bindings));
        mapping.buttons[row] =
            M_FirstPadButton(bindings, MIN(count, ARRAY_SIZE(bindings)));
    }
    return mapping;
}

// Gives every row of mapping that shows button the replacement, as the
// original's ReassignButton does.
static void M_ReassignButton(
    M_MAPPING *const mapping, const M_PAD_BUTTON *const button,
    const M_PAD_BUTTON replacement)
{
    for (int32_t i = 0; i < M_MAPPING_ROW_COUNT; i++) {
        if (M_SameButton(&mapping->buttons[i], button)) {
            mapping->buttons[i] = replacement;
        }
    }
}

// Asks the SDL host for the bindings that make both sides' rows true.
static void M_CommitMappings(const M_OPTIONS *const options)
{
    for (SIDE_ID side = SIDE_P1; side <= SIDE_P2; side++) {
        for (size_t i = 0; i < M_MAPPING_ROW_COUNT; i++) {
            const M_PAD_BUTTON *const before =
                &options->committed[side].buttons[i];
            const M_PAD_BUTTON *const after =
                &options->mappings[side].buttons[i];
            if (M_SameButton(before, after)) {
                continue;
            }
            if (before->bound) {
                Host_RequestUnbind(side, m_KeyActions[i], before->binding);
            }
            if (after->bound) {
                Host_RequestBind(side, m_KeyActions[i], after->binding);
            }
        }
    }
}

// Shows a row's button as two digits on the sprite at index and the one
// after it, or hides both when the row has none.
static void M_ShowButtonDigits(
    const int32_t index, const M_PAD_BUTTON *const button)
{
    const int32_t number = button->bound ? M_PadNumber(button->binding) : -1;
    ANM_VM *const vm = Menu_GetSprite(index);
    if (number < 0) {
        vm[0].visible = false;
        vm[1].visible = false;
        return;
    }
    M_SetVariant(index, number / 10 * 2);
    M_SetVariant(index + 1, number % 10 * 2);
    vm[0].visible = true;
    vm[1].visible = true;
}

static void M_ShowMapping(const M_OPTIONS *const options)
{
    const M_MAPPING *const mapping = &options->mappings[options->key_side];
    for (int32_t i = 0; i < M_SHOWN_ROW_COUNT; i++) {
        M_ShowButtonDigits(M_SPRITE_KEY_DIGITS + i * 2, &mapping->buttons[i]);
    }
}

static bool M_IsKeyboard(const int32_t device)
{
    return device >= SETTINGS_DEVICE_KEYBOARD;
}

// Dims the button rows and their digits while the side plays on a
// keyboard.
static void M_DimButtonRows(const M_OPTIONS *const options)
{
    const int32_t device = g_Settings->devices[options->key_side];
    const uint32_t color = M_IsKeyboard(device) ? M_DIM_COLOR : M_LIT_COLOR;
    for (int32_t i = 0; i < M_SHOWN_ROW_COUNT; i++) {
        Menu_GetSprite(M_SPRITE_KEY_ROWS + M_KEY_ROW_SHOOT + i)->color = color;
    }
    for (int32_t i = 0; i < M_SHOWN_ROW_COUNT * 2; i++) {
        Menu_GetSprite(M_SPRITE_KEY_DIGITS + i)->color = color;
    }
}

// Shows the side, its device and its charge choice.
static void M_ShowSide(const M_OPTIONS *const options)
{
    const SIDE_ID side = options->key_side;
    Menu_ShowEntryFrame(side, M_SPRITE_SIDE);
    Menu_ShowEntryFrame(g_Settings->charges[side], M_SPRITE_CHARGE);
    Menu_ShowEntryFrame(g_Settings->devices[side], M_SPRITE_DEVICE);
    Menu_ShowEntryFrame(g_Settings->charges[side], M_SPRITE_FOCUS_ROW);
    M_DimButtonRows(options);
}

// Returns whether a side may use device while the other side uses other:
// not the same pad, and no two choices that share keyboard keys.
static bool M_DevicesFit(const int32_t device, const int32_t other)
{
    switch (other) {
    case SETTINGS_DEVICE_PAD1:
    case SETTINGS_DEVICE_PAD2:
        return device != other;
    case SETTINGS_DEVICE_KEYBOARD:
        return !M_IsKeyboard(device);
    case SETTINGS_DEVICE_KEYBOARD_LEFT:
    case SETTINGS_DEVICE_KEYBOARD_RIGHT:
        return device != SETTINGS_DEVICE_KEYBOARD && device != other;
    default:
        return true;
    }
}

// Steps the side's device by step to the next that fits the other side's.
static void M_StepDevice(const M_OPTIONS *const options, const int32_t step)
{
    const SIDE_ID side = options->key_side;
    SETTINGS settings = *g_Settings;
    int32_t *const device = &settings.devices[side];
    const int32_t other = settings.devices[1 - side];
    do {
        *device =
            (*device + step + SETTINGS_DEVICE_COUNT) % SETTINGS_DEVICE_COUNT;
    } while (!M_DevicesFit(*device, other));
    Settings_Set(&settings);
    Menu_ShowEntryFrame(*device, M_SPRITE_DEVICE);
    M_DimButtonRows(options);
}

static void M_ToggleCharge(const M_OPTIONS *const options)
{
    const SIDE_ID side = options->key_side;
    SETTINGS settings = *g_Settings;
    settings.charges[side] = 1 - settings.charges[side];
    Settings_Set(&settings);
    Menu_ShowEntryFrame(settings.charges[side], M_SPRITE_CHARGE);
    Menu_ShowEntryFrame(settings.charges[side], M_SPRITE_FOCUS_ROW);
}

// Changes the choice of the key config's row at the cursor by step.
static void M_ChangeKeyOption(M_OPTIONS *const options, const int32_t step)
{
    switch (options->cursor) {
    case M_KEY_ROW_SIDE:
        options->key_side = (SIDE_ID)(1 - options->key_side);
        M_ShowSide(options);
        break;
    case M_KEY_ROW_DEVICE:
        M_StepDevice(options, step);
        break;
    case M_KEY_ROW_CHARGE:
        M_ToggleCharge(options);
        break;
    default:
        return;
    }
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
}

// Gives a pad button that went down to the button row at the cursor, on a
// side that plays on a pad. The SDL host reports a press once, as the
// original assigns a held button once.
static void M_AssignPressed(M_OPTIONS *const options)
{
    const SIDE_ID side = options->key_side;
    if (M_IsKeyboard(g_Settings->devices[side])) {
        return;
    }
    INPUT_BINDING pressed = {};
    if (!Host_GetPadPress(&pressed) || M_PadNumber(pressed) < 0) {
        return;
    }
    if (options->cursor < M_KEY_ROW_SHOOT || options->cursor > M_KEY_ROW_MENU) {
        return;
    }
    M_MAPPING *const mapping = &options->mappings[side];
    M_PAD_BUTTON *const row =
        &mapping->buttons[options->cursor - M_KEY_ROW_SHOOT];
    const M_PAD_BUTTON button = { true, pressed };
    M_ReassignButton(mapping, &button, *row);
    *row = button;
    Sound_PlayEffect(SOUND_EFFECT_OK);
}

// Puts back the side's rows as the key config opened with them, and its
// device and charge choice.
static void M_ResetSide(M_OPTIONS *const options)
{
    const SIDE_ID side = options->key_side;
    Sound_PlayEffect(SOUND_EFFECT_OK);
    memcpy(options->mappings, options->committed, sizeof(options->mappings));
    SETTINGS settings = *g_Settings;
    settings.charges[side] = SETTINGS_CHARGE_SLOW;
    settings.devices[side] = (int32_t)side;
    Settings_Set(&settings);
    M_ShowSide(options);
}

static CHAIN_STATUS M_LeaveKeyConfig(M_OPTIONS *const options)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    M_SetState(options, M_STATE_OPTIONS);
    M_CommitMappings(options);
    options->cursor = M_ROW_KEY_CONFIG;
    return CHAIN_CONTINUE;
}

static void M_KeyConfigBegin(M_OPTIONS *const options)
{
    if (options->input_lockout == 0) {
        Menu_Interrupt(4);
        Menu_StepSprites();
        Menu_ShowChoice(
            M_SPRITE_KEY_ROWS, M_KEY_CONFIG_ROW_COUNT, options->cursor);
        for (SIDE_ID side = SIDE_P1; side <= SIDE_P2; side++) {
            options->mappings[side] = M_CurrentMapping(side);
        }
        memcpy(
            options->committed, options->mappings, sizeof(options->mappings));
        const SIDE_ID side = options->key_side;
        Menu_ShowEntryFrame(side, M_SPRITE_SIDE);
        Menu_ShowEntryFrame(g_Settings->devices[side], M_SPRITE_DEVICE);
        Menu_ShowEntryFrame(g_Settings->charges[side], M_SPRITE_CHARGE);
        M_ShowMapping(options);
        options->prev_cursor = -1;
    }
    M_RenderHelp(m_KeyConfigHelp, ARRAY_SIZE(m_KeyConfigHelp));
}

static CHAIN_STATUS M_KeyConfigUpdate(M_OPTIONS *const options)
{
    const int32_t moved =
        Menu_MoveCursor(&options->cursor, M_KEY_CONFIG_ROW_COUNT);
    if (moved != 0) {
        // A side on a keyboard skips the button rows.
        if (M_IsKeyboard(g_Settings->devices[options->key_side])) {
            while (options->cursor >= M_KEY_ROW_SHOOT
                   && options->cursor <= M_KEY_ROW_MENU) {
                options->cursor += moved;
            }
        }
        Menu_ShowChoice(
            M_SPRITE_KEY_ROWS, M_KEY_CONFIG_ROW_COUNT, options->cursor);
    }
    M_ShowHelp(options);
    M_ShowMapping(options);
    M_AssignPressed(options);
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_left)) {
        M_ChangeKeyOption(options, -1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_right)) {
        M_ChangeKeyOption(options, 1);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        if (options->cursor == M_KEY_ROW_RESET) {
            M_ResetSide(options);
        } else if (options->cursor == M_KEY_ROW_QUIT) {
            return M_LeaveKeyConfig(options);
        }
    }
    return M_Count(options);
}

void Options_Preview(void)
{
    Menu_Interrupt(3);
    Menu_StepSprites();
    int32_t cursor = 0;
    Menu_ShowChoice(M_SPRITE_ROWS, M_ROW_COUNT, cursor);
    M_RenderHelp(m_OptionsHelp, ARRAY_SIZE(m_OptionsHelp));
    M_ShowVolumes();
    if (Menu_MoveCursor(&cursor, M_ROW_COUNT) != 0) {
        Menu_ShowChoice(M_SPRITE_ROWS, M_ROW_COUNT, cursor);
    }
    Menu_ShowHelp(cursor);
    // The title shows the lives over five sprites, the color's among them.
    Menu_ShowChoice(M_SPRITE_LIVES, 5, g_Settings->lives);
    Menu_ShowChoice(M_SPRITE_COLOR, 2, g_Settings->color);
    Menu_ShowChoice(M_SPRITE_MUSIC, 3, g_Settings->music);
    Menu_ShowChoice(M_SPRITE_WINDOW, 2, Host_IsFullscreen() ? 0 : 1);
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

// Opens the options at the title menu's cursor, which the title set to 0,
// with the key config on P1.
static RESULT M_Begin(const SCENE from)
{
    memset(&m_Options, 0, sizeof(m_Options));
    M_SetState(&m_Options, M_STATE_OPTIONS);
    m_Options.cursor = g_Menu->cursor;
    m_Options.pending_windowed = Host_IsFullscreen() ? 0 : 1;
    m_Options.saved_color = g_Settings->color;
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
