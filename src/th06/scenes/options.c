#include "th06/scenes/options.h"

#include "th06/anm.h"
#include "th06/buttons.h"
#include "th06/menu.h"
#include "th06/session.h"
#include "th06/settings.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 1
#define M_MAPPING_COUNT (BUTTONS_ACTION_skip + 1)
#define M_SELECTED_COLOR COLOR_ARGB(0xff, 0x00, 0x80, 0x00)
#define M_UNSELECTED_COLOR COLOR_ARGB(0x80, 0x00, 0x40, 0x00)

typedef enum {
    M_STATE_OPTIONS,
    M_STATE_KEY_CONFIG,
} M_STATE;

// Holds a pad button that a row of the key configuration shows.
typedef struct {
    bool bound;
    INPUT_BINDING binding;
} M_PAD_BUTTON;

// Holds the rows of the key configuration, in the original's order,
// which is also the order of the first actions of g_InputSchema: shoot,
// bomb, focus, menu, up, down, left, right, skip.
typedef struct {
    M_PAD_BUTTON buttons[M_MAPPING_COUNT];
} M_MAPPING;

typedef struct {
    M_STATE state;
    int32_t cursor;
    int32_t frames;
    M_MAPPING mapping;
    // Holds the rows that the bindings had when the screen opened or when
    // the defaults were chosen, and whether they were.
    M_MAPPING committed;
    bool reset_pad;
    // Holds the window mode that the options show: 0 for fullscreen, 1 for
    // windowed.
    int32_t pending_windowed;
} M_OPTIONS;

// Runs one page of the options. Unlike th07's, it has no begin hook: the
// original opens each page from the one it leaves.
typedef struct {
    // Moves the cursor and takes the choice each frame.
    CHAIN_STATUS (*update)(M_OPTIONS *options);
} M_PAGE_STRATEGY;

// Names the gamepad buttons that the configuration assigns, so that it
// shows each as a number, as the original shows its pad's button numbers.
// The default buttons come first, in the order of the original's default
// numbers: shoot 0, bomb 1, focus 2, skip 3, menu 4. The d-pad is left out:
// like the sticks and the hats, it moves the cursor only, as the pad's
// directions do in the original.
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

static M_OPTIONS m_Options;

// Returns the window mode as the original's windowed setting: 0 for
// fullscreen, 1 for windowed.
static int32_t M_CurrentWindowed(void)
{
    return Host_IsFullscreen() ? 0 : 1;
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

// Returns the first pad button of bindings that the configuration can show.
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
    for (size_t action = 0; action < M_MAPPING_COUNT; action++) {
        INPUT_BINDING bindings[16];
        size_t count =
            Host_GetBindings(0, action, bindings, ARRAY_SIZE(bindings));
        if (count > ARRAY_SIZE(bindings)) {
            count = ARRAY_SIZE(bindings);
        }
        mapping.buttons[action] = M_FirstPadButton(bindings, count);
    }
    return mapping;
}

// Returns the rows of the default bindings of g_InputSchema: the gamepad's
// first button, or else the joystick's.
static M_MAPPING M_DefaultMapping(void)
{
    M_MAPPING mapping = {};
    for (size_t action = 0; action < M_MAPPING_COUNT; action++) {
        const INPUT_ACTION *const entry = &g_InputSchema.actions[action];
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
            }
        }
        mapping.buttons[action] = M_FirstPadButton(bindings, count);
    }
    return mapping;
}

// Gives every row that shows button the replacement, as the original's
// ReassignButton does. keep_shared spares the shoot and focus rows, which
// may share a button.
static void M_ReassignButton(
    M_OPTIONS *const options, const M_PAD_BUTTON *const button,
    const M_PAD_BUTTON replacement, const bool keep_shared)
{
    M_PAD_BUTTON *const buttons = options->mapping.buttons;
    for (int32_t i = 0; i < M_MAPPING_COUNT; i++) {
        const bool shared =
            i == BUTTONS_ACTION_shoot || i == BUTTONS_ACTION_focus;
        if ((!keep_shared || !shared) && M_SameButton(&buttons[i], button)) {
            buttons[i] = replacement;
        }
    }
}

// Asks the SDL host for the bindings that make the rows true: the pad defaults
// first when they were chosen, then each row that changed. Sets the
// shared focus of the buttons by the shoot and focus rows.
static void M_CommitMapping(const M_OPTIONS *const options)
{
    if (options->reset_pad) {
        Host_RequestResetPadBindings();
    }
    for (size_t i = 0; i < M_MAPPING_COUNT; i++) {
        const M_PAD_BUTTON *const before = &options->committed.buttons[i];
        const M_PAD_BUTTON *const after = &options->mapping.buttons[i];
        if (M_SameButton(before, after)) {
            continue;
        }
        if (before->bound) {
            Host_RequestUnbind(0, i, before->binding);
        }
        if (after->bound) {
            Host_RequestBind(0, i, after->binding);
        }
    }
    const M_PAD_BUTTON *const buttons = options->mapping.buttons;
    Buttons_SetSharedFocus(
        buttons[BUTTONS_ACTION_shoot].bound
        && M_SameButton(
            &buttons[BUTTONS_ACTION_shoot], &buttons[BUTTONS_ACTION_focus]));
}

// Returns the rows that the Default row sets: shot and focus on shot's
// default button, bomb on its default, the rest unbound, as the original's
// table { 0, 1, 0, -1, ... }.
static M_MAPPING M_ResetMapping(void)
{
    const M_MAPPING defaults = M_DefaultMapping();
    M_MAPPING mapping = {};
    mapping.buttons[BUTTONS_ACTION_shoot] =
        defaults.buttons[BUTTONS_ACTION_shoot];
    mapping.buttons[BUTTONS_ACTION_bomb] =
        defaults.buttons[BUTTONS_ACTION_bomb];
    mapping.buttons[BUTTONS_ACTION_focus] =
        defaults.buttons[BUTTONS_ACTION_shoot];
    return mapping;
}

static void M_HighlightOption(
    const M_OPTIONS *const options, const int32_t sprite, const int32_t row,
    const int32_t value, const int32_t current)
{
    ANM_VM *const vm = Menu_GetSprite(sprite);
    if (value != current) {
        Anm_SetSprite(vm, vm->base_sprite);
        vm->scale_x = 1.0f;
        vm->scale_y = 1.0f;
        vm->pos_offset = (VEC3) {};
    } else {
        Anm_SetSprite(
            vm, vm->base_sprite + (vm->base_sprite < 0x122 ? 0x7a : 0x73));
        vm->pos_offset = (VEC3) { -2.0f, -2.0f, 0.0f };
    }
    if (row != options->cursor) {
        vm->color = (vm->color & 0xffffff) | 0x80000000;
    } else {
        vm->color = (vm->color & 0xffffff) | 0xff000000;
        vm->pos_offset =
            Vec3_Add(vm->pos_offset, (VEC3) { -4.0f, -4.0f, 0.0f });
    }
}

static void M_CycleSetting(
    int32_t *const value, const int32_t count, const int32_t step)
{
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    *value += step;
    if (*value < 0) {
        *value = count - 1;
    } else if (*value >= count) {
        *value = 0;
    }
}

static void M_ChangeOption(M_OPTIONS *const options, const int32_t step)
{
    SETTINGS settings = *g_Settings;
    int32_t sound = settings.sound ? 1 : 0;
    switch (options->cursor) {
    case 0:
        M_CycleSetting(&settings.lives, 5, step);
        break;
    case 1:
        M_CycleSetting(&settings.bombs, 4, step);
        break;
    case 2:
        M_CycleSetting(&settings.color, 2, step);
        break;
    case 3:
        Sound_StopMusic();
        M_CycleSetting(&settings.music, 3, step);
        Settings_Set(&settings);
        Sound_PlayMusic(MENU_MUSIC);
        break;
    case 4:
        M_CycleSetting(&sound, 2, step);
        settings.sound = sound != 0;
        break;
    case 5:
        M_CycleSetting(&options->pending_windowed, 2, step);
        break;
    default:
        break;
    }
    Settings_Set(&settings);
}

// Puts back the settings of the reset row.
static void M_ResetSettings(void)
{
    SETTINGS settings = *g_Settings;
    settings.lives = 2;
    settings.bombs = 3;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.sound = true;
    settings.difficulty = DIFFICULTY_NORMAL;
    Settings_Set(&settings);
}

static CHAIN_STATUS M_OptionsUpdate(M_OPTIONS *const options)
{
    Menu_MoveCursor(&options->cursor, 9);
    int32_t label = 8;
    for (int32_t i = 0; i < 9; i++) {
        if (i >= 5 && i <= 7) {
            M_HighlightOption(options, i + 0x43, i, i, options->cursor);
        } else {
            M_HighlightOption(options, label++, i, i, options->cursor);
        }
    }
    int32_t vm = label;
    for (int32_t i = 0; i < 5; i++) {
        M_HighlightOption(options, vm++, 0, i, g_Settings->lives);
    }
    for (int32_t i = 0; i < 4; i++) {
        M_HighlightOption(options, vm++, 1, i, g_Settings->bombs);
    }
    for (int32_t i = 0; i < 2; i++) {
        M_HighlightOption(options, vm++, 2, i, g_Settings->color);
    }
    for (int32_t i = 0; i < 2; i++) {
        M_HighlightOption(options, vm++, 4, i, g_Settings->sound ? 1 : 0);
    }
    for (int32_t i = 0; i < 3; i++) {
        M_HighlightOption(options, 0x4d + i, 3, i, g_Settings->music);
    }
    for (int32_t i = 0; i < 2; i++) {
        M_HighlightOption(options, 0x4b + i, 5, i, options->pending_windowed);
    }
    if (options->frames < 0x20) {
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        M_ChangeOption(options, -1);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        options->cursor = 8;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        M_ChangeOption(options, 1);
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return CHAIN_CONTINUE;
    }
    switch (options->cursor) {
    case 7:
        options->state = M_STATE_KEY_CONFIG;
        options->frames = 0;
        Menu_Interrupt(5);
        options->cursor = 0;
        Sound_PlayEffect(SOUND_EFFECT_OK);
        // The original also unbinds the pad's up and down while the screen
        // is open, so that they move the cursor only.
        options->mapping = M_CurrentMapping();
        options->committed = options->mapping;
        options->reset_pad = false;
        break;
    case 6:
        Sound_StopMusic();
        M_ResetSettings();
        Sound_PlayMusic(MENU_MUSIC);
        break;
    case 8:
        Menu_Interrupt(2);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        // The original restarts to change the window mode. the SDL host
        // changes it after the tick instead.
        if (options->pending_windowed != M_CurrentWindowed()) {
            Host_RequestFullscreen(options->pending_windowed == 0);
        }
        // The original restarts for a new color depth too.
        Result_Log(
            Gfx_SetScreen16Bit(g_Settings->color == SETTINGS_COLOR_16),
            LOG_LEVEL_WARNING);
        Menu_SetReturn(MENU_RETURN_MENU, 6);
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    default:
        break;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_KeyConfigUpdate(M_OPTIONS *const options)
{
    Menu_MoveCursor(&options->cursor, 11);
    int32_t vm = 0x22;
    for (int32_t i = 0; i < 11; i++) {
        Menu_ShowEntry(
            Menu_GetSprite(vm++), i, options->cursor, M_SELECTED_COLOR,
            M_UNSELECTED_COLOR, 0x73);
    }
    for (int32_t i = 0; i < M_MAPPING_COUNT; i++) {
        ANM_VM *const sprite = Menu_GetSprite(vm++);
        sprite->visible = options->mapping.buttons[i].bound;
        if (sprite->visible) {
            Menu_ShowEntry(
                sprite, i, options->cursor, M_SELECTED_COLOR,
                M_UNSELECTED_COLOR, 0x73);
        }
    }
    for (int32_t i = 0; i < M_MAPPING_COUNT * 2; i++) {
        ANM_VM *const sprite = Menu_GetSprite(vm++);
        const M_PAD_BUTTON *const button = &options->mapping.buttons[i / 2];
        sprite->visible = button->bound;
        if (!sprite->visible) {
            continue;
        }
        const int32_t number = M_PadNumber(button->binding);
        Anm_SetSprite(sprite, (i % 2 == 0 ? number / 10 : number % 10) + 0x100);
        sprite->base_sprite = sprite->sprite;
        Menu_ShowEntry(
            sprite, i / 2, options->cursor, M_SELECTED_COLOR,
            M_UNSELECTED_COLOR, 0x7a);
    }
    if (options->frames < 0x20) {
        return CHAIN_CONTINUE;
    }
    INPUT_BINDING pressed;
    if (Host_GetPadPress(&pressed) && M_PadNumber(pressed) >= 0
        && options->cursor < M_MAPPING_COUNT) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_PAD_BUTTON *const row = &options->mapping.buttons[options->cursor];
        const M_PAD_BUTTON button = { true, pressed };
        M_ReassignButton(
            options, &button, *row,
            options->cursor == BUTTONS_ACTION_shoot
                || options->cursor == BUTTONS_ACTION_focus);
        *row = button;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return CHAIN_CONTINUE;
    }
    if (options->cursor == 9) {
        options->committed = M_DefaultMapping();
        options->mapping = M_ResetMapping();
        options->reset_pad = true;
    } else if (options->cursor == 10) {
        options->state = M_STATE_OPTIONS;
        options->frames = 0;
        Menu_Interrupt(3);
        options->cursor = 7;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        M_CommitMapping(options);
    }
    return CHAIN_CONTINUE;
}

static const M_PAGE_STRATEGY m_OptionsPage = {
    .update = M_OptionsUpdate,
};

static const M_PAGE_STRATEGY m_KeyConfigPage = {
    .update = M_KeyConfigUpdate,
};

static const M_PAGE_STRATEGY *const m_Pages[] = {
    [M_STATE_OPTIONS] = &m_OptionsPage,
    [M_STATE_KEY_CONFIG] = &m_KeyConfigPage,
};

static CHAIN_STATUS M_Update(void)
{
    M_OPTIONS *const options = &m_Options;
    const CHAIN_STATUS status = m_Pages[options->state]->update(options);
    options->frames++;
    return status;
}

// Opens the options at the menu's cursor. The calc that opens them counts
// as their first frame, as the title counts it.
static RESULT M_Begin(const SCENE from)
{
    memset(&m_Options, 0, sizeof(m_Options));
    m_Options.state = M_STATE_OPTIONS;
    m_Options.cursor = g_Menu->cursor;
    m_Options.frames = 1;
    m_Options.pending_windowed = M_CurrentWindowed();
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
