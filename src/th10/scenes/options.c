#include "th10/scenes/options.h"

#include "th10/anm.h"
#include "th10/buttons.h"
#include "th10/menu.h"
#include "th10/settings.h"
#include "th10/sound.h"

#include "core/base/utils.h"
#include "core/host.h"
#include "core/input/names.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 6

// title.anm's scripts: the option menu, the key configuration and the
// arrows beside the title menu.
#define M_OPTIONS_SCRIPT 1
#define M_KEYS_SCRIPT 2
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
// The children of the option menu's sprite: the two labels of the hints,
// and the hundreds, tens and ones of each volume, drawn twice over.
#define M_HINT_CHILD 0x1f
#define M_BGM_DIGITS_CHILD 0x25
#define M_BGM_LIT_DIGITS_CHILD 0x29
#define M_SE_DIGITS_CHILD 0x2d
#define M_SE_LIT_DIGITS_CHILD 0x31
// The children of the key configuration's sprite: the tens and ones of
// each row's button, drawn twice over.
#define M_KEY_DIGITS_CHILD 67
#define M_KEY_LIT_DIGITS_CHILD 77
// title.anm's sprites: the digits from 0, and the lit digits from 0.
#define M_DIGIT_SPRITE 0x33
#define M_LIT_DIGIT_SPRITE 0x3d

#define M_ENTRY_OPENED 0x11
#define M_ENTRY_SHOWN 7
#define M_CHOSEN 6
#define M_RESTART 3
#define M_HIDE 2

#define M_SE_PREVIEW 4
#define M_SE_OK 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12

#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 10
#define M_PREVIEW_CALCS 60
#define M_VOLUME_STEP 5
#define M_BGM_DEFAULT 100
#define M_SE_DEFAULT 80

// Names the phases of both screens.
typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_ACTIVE = 2,
    M_PHASE_LEAVE = 4,
} M_PHASE;

typedef enum {
    M_ROW_HINTS,
    M_ROW_BGM_VOLUME,
    M_ROW_SE_VOLUME,
    M_ROW_KEY_CONFIG,
    M_ROW_DEFAULTS,
    M_ROW_QUIT,
    M_ROW_COUNT,
} M_ROW;

// Names the rows of the key configuration after its buttons.
typedef enum {
    M_KEY_ROW_DEFAULTS = 5,
    M_KEY_ROW_QUIT = 6,
    M_KEY_ROW_COUNT = 7,
} M_KEY_ROW;

#define M_BUTTON_COUNT 5

typedef struct {
    bool bound;
    INPUT_BINDING binding;
} M_PAD_BUTTON;

// Holds the pad buttons of the key configuration, in the original's order:
// shoot, bomb, focus, pause, skip.
typedef struct {
    M_PAD_BUTTON buttons[M_BUTTON_COUNT];
} M_MAPPING;

typedef struct {
    M_MAPPING mapping;
    // Holds the buttons that the bindings had when the screen opened.
    M_MAPPING committed;
} M_OPTIONS;

static const BUTTONS_ACTION m_KeyActions[M_BUTTON_COUNT] = {
    BUTTONS_ACTION_shoot, BUTTONS_ACTION_bomb, BUTTONS_ACTION_focus,
    BUTTONS_ACTION_menu,  BUTTONS_ACTION_skip,
};

// Names the gamepad buttons that the configuration assigns, so that it
// shows each as a number, as the original shows its pad's button numbers.
// The default buttons come first, in the order of the original's default
// numbers: shoot 0, bomb 1, focus 2, pause 3, skip 4.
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

// The two hint labels of each hint mode.
static const int32_t m_HintSprites[][2] = {
    [SETTINGS_HINTS_OFF] = { 0x2e, 0x2f },
    [SETTINGS_HINTS_ON] = { 0x30, 0x31 },
    [SETTINGS_HINTS_RECORD] = { 0x2c, 0x2d },
};

static M_OPTIONS m_Options;

// Returns whether the timer reached a new multiple of interval.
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

static void M_ShowHints(void)
{
    const int32_t *const sprites = m_HintSprites[g_Settings->hints];
    M_SetSprite(M_OPTIONS_SCRIPT, M_HINT_CHILD, sprites[0]);
    M_SetSprite(M_OPTIONS_SCRIPT, M_HINT_CHILD + 1, sprites[1]);
}

// Shows volume on the three digits from child, in the digits from sprite,
// without the leading zeros.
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
    M_ShowVolumes();
}

// Steps hints one mode back or forward, wrapping.
static void M_StepHints(const int32_t delta)
{
    SETTINGS settings = *g_Settings;
    const int32_t count = (int32_t)ARRAY_SIZE(m_HintSprites);
    settings.hints = (settings.hints + delta + count) % count;
    Settings_Set(&settings);
    M_ShowHints();
    Sound_PlayEffect(M_SE_MOVE);
}

// Lowers a volume by a step, to 0 below a step.
static int32_t M_Lower(const int32_t volume)
{
    return volume < M_VOLUME_STEP ? 0 : volume - M_VOLUME_STEP;
}

static int32_t M_Raise(const int32_t volume)
{
    return volume + M_VOLUME_STEP > 100 ? 100 : volume + M_VOLUME_STEP;
}

static void M_ShowRow(const int32_t script)
{
    Menu_InterruptNow(script, M_RESTART);
    Menu_Interrupt(script, (int16_t)(g_Menu->cursor.selection + M_ENTRY_SHOWN));
}

static void M_Leave(const int32_t sound)
{
    Menu_Interrupt(M_OPTIONS_SCRIPT, M_CHOSEN);
    Sound_PlayEffect(sound);
    Menu_SetPhase(M_PHASE_LEAVE);
}

// Steps the row at the cursor by delta: the hints one mode, a volume one
// step.
static void M_StepRow(const int32_t delta)
{
    const int32_t bgm = g_Settings->bgm_volume;
    const int32_t se = g_Settings->se_volume;
    switch ((M_ROW)g_Menu->cursor.selection) {
    case M_ROW_HINTS:
        M_StepHints(delta);
        break;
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

// Plays the sound effect volume's preview, and takes left and right: both
// in one calc step back, then forward.
static void M_ChangeRow(void)
{
    if (g_Menu->cursor.selection == M_ROW_SE_VOLUME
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
    switch ((M_ROW)g_Menu->cursor.selection) {
    case M_ROW_QUIT:
        M_Leave(M_SE_CANCEL);
        break;
    case M_ROW_DEFAULTS: {
        SETTINGS settings = *g_Settings;
        settings.bgm_volume = M_BGM_DEFAULT;
        settings.se_volume = M_SE_DEFAULT;
        settings.hints = SETTINGS_HINTS_OFF;
        Settings_Set(&settings);
        M_ShowVolumes();
        M_ShowHints();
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

static void M_UpdateOptions(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(M_ROW_COUNT);
        Menu_Select(M_ROW_HINTS);
        Menu_Spawn(M_OPTIONS_SCRIPT);
        M_ShowVolumes();
        Menu_SetPhase(M_PHASE_OPEN);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_ACTIVE);
            Menu_InterruptNow(M_OPTIONS_SCRIPT, M_RESTART);
            M_ShowHints();
            Menu_Interrupt(
                M_OPTIONS_SCRIPT,
                (int16_t)(g_Menu->cursor.selection + M_ENTRY_OPENED));
        }
        break;
    case M_PHASE_ACTIVE:
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowRow(M_OPTIONS_SCRIPT);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            if (g_Menu->cursor.selection == M_ROW_QUIT) {
                M_Leave(M_SE_CANCEL);
            } else {
                Sound_PlayEffect(M_SE_CANCEL);
                Menu_Select(M_ROW_QUIT);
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
        if (g_Menu->cursor.selection == M_ROW_KEY_CONFIG) {
            Menu_SetScreen(MENU_SCREEN_KEY_CONFIG);
            Menu_Push();
        } else if (g_Menu->cursor.selection == M_ROW_QUIT) {
            Menu_InterruptNow(M_LEFT_SCRIPT, M_HIDE);
            Menu_InterruptNow(M_RIGHT_SCRIPT, M_HIDE);
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Menu_Pop();
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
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

static M_MAPPING M_CurrentMapping(void)
{
    M_MAPPING mapping = {};
    for (size_t row = 0; row < M_BUTTON_COUNT; row++) {
        INPUT_BINDING bindings[16];
        size_t count = Host_GetBindings(
            0, m_KeyActions[row], bindings, ARRAY_SIZE(bindings));
        if (count > ARRAY_SIZE(bindings)) {
            count = ARRAY_SIZE(bindings);
        }
        for (size_t i = 0; i < count; i++) {
            if (M_PadNumber(bindings[i]) >= 0) {
                mapping.buttons[row] = (M_PAD_BUTTON) { true, bindings[i] };
                break;
            }
        }
    }
    return mapping;
}

// Asks the host for the bindings that make the rows true, for each row that
// changed since the screen opened.
static void M_CommitMapping(void)
{
    for (size_t i = 0; i < M_BUTTON_COUNT; i++) {
        const M_PAD_BUTTON *const before = &m_Options.committed.buttons[i];
        const M_PAD_BUTTON *const after = &m_Options.mapping.buttons[i];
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

// Shows a row's button on the two digits from child, or hides both when
// the row has none.
static void M_ShowButton(const int32_t child, const M_PAD_BUTTON *button)
{
    const int32_t number = button->bound ? M_PadNumber(button->binding) : -1;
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
        const M_PAD_BUTTON *const button = &m_Options.mapping.buttons[i];
        M_ShowButton(M_KEY_DIGITS_CHILD + i * 2, button);
        M_ShowButton(M_KEY_LIT_DIGITS_CHILD + i * 2, button);
    }
}

// Shows the buttons that the bindings had when the screen opened.
static void M_RevertMapping(void)
{
    m_Options.mapping = m_Options.committed;
    M_ShowMapping();
}

// Gives the row at the cursor the pressed button, and the button it had to
// each other row that showed the pressed one.
static void M_AssignButton(const M_PAD_BUTTON button)
{
    M_PAD_BUTTON *const row =
        &m_Options.mapping.buttons[g_Menu->cursor.selection];
    if (M_SameButton(row, &button)) {
        return;
    }
    for (int32_t i = 0; i < M_BUTTON_COUNT; i++) {
        M_PAD_BUTTON *const other = &m_Options.mapping.buttons[i];
        if (other != row && M_SameButton(other, &button)) {
            *other = *row;
        }
    }
    *row = button;
    M_ShowMapping();
    Sound_PlayEffect(M_SE_OK);
}

static void M_LeaveKeys(void)
{
    Sound_PlayEffect(M_SE_CANCEL);
    Menu_Interrupt(M_KEYS_SCRIPT, M_CHOSEN);
    Menu_SetPhase(M_PHASE_LEAVE);
}

static void M_UpdateKeysMenu(void)
{
    if (Menu_MoveCursor()) {
        Sound_PlayEffect(M_SE_MOVE);
        M_ShowRow(M_KEYS_SCRIPT);
    }
    // The host reports a press once, as the original assigns a held
    // button once.
    INPUT_BINDING pressed = {};
    if (Host_GetPadPress(&pressed) && M_PadNumber(pressed) >= 0
        && g_Menu->cursor.selection < M_BUTTON_COUNT) {
        M_AssignButton((M_PAD_BUTTON) { true, pressed });
    }
    const int32_t row = g_Menu->cursor.selection;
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
        Menu_SetCount(M_KEY_ROW_COUNT);
        Menu_Select(0);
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
                (int16_t)(g_Menu->cursor.selection + M_ENTRY_OPENED));
        }
        break;
    case M_PHASE_ACTIVE:
        M_UpdateKeysMenu();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            Menu_SetScreen(MENU_SCREEN_OPTIONS);
            Menu_Pop();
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
