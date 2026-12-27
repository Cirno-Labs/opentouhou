#include "th095/scenes/options.h"

#include "th095/buttons.h"
#include "th095/menu.h"
#include "th095/settings.h"
#include "th095/sound.h"

#include "core/base/utils.h"
#include "core/host.h"
#include "core/input/names.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 4

#define M_HEADING_SCRIPT 0x6a
#define M_FIRST_SCRIPT 0x6b
#define M_SCRIPT_COUNT 23
#define M_DIGIT_SPRITE 0x66

#define M_OPEN_CALCS 30
#define M_VOLUME_STEP 5
#define M_VOLUME_MAX 100
#define M_PREVIEW_CALCS 40

typedef enum {
    M_SCRIPT_PHOTO_TENS = 0x72,
    M_SCRIPT_AIM_TENS = 0x74,
    M_SCRIPT_MENU_TENS = 0x76,
    M_SCRIPT_FULLSCREEN = 0x78,
    M_SCRIPT_WINDOWED = 0x79,
    M_SCRIPT_BGM_HUNDREDS = 0x7a,
    M_SCRIPT_SE_HUNDREDS = 0x7e,
} M_SCRIPT;

typedef enum {
    M_DISMISS = 1,
    M_SELECT_ROW = 2, // and M_SELECT_ROW + 1 deselects
    M_MODE_ACTIVE = 4,
    M_MODE_INACTIVE = 5,
} M_INTERRUPT;

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_ACTIVE = 1,
} M_PHASE;

typedef enum {
    M_ROW_PHOTO,
    M_ROW_AIM,
    M_ROW_MENU,
    M_ROW_WINDOW,
    M_ROW_BGM_VOLUME,
    M_ROW_SE_VOLUME,
    M_ROW_EXIT,
    M_ROW_COUNT,
} M_ROW;

#define M_BUTTON_COUNT 3

typedef struct {
    bool bound;
    INPUT_BINDING binding;
} M_PAD_BUTTON;

typedef struct {
    M_PAD_BUTTON buttons[M_BUTTON_COUNT]; // by M_ROW
} M_MAPPING;

typedef struct {
    M_MAPPING mapping;
    M_MAPPING committed;
    bool windowed;
    bool was_windowed;
} M_OPTIONS;

// The row of each script from M_FIRST_SCRIPT on.
static const M_ROW m_ScriptRows[M_SCRIPT_COUNT] = {
    M_ROW_PHOTO,      M_ROW_AIM,        M_ROW_MENU,       M_ROW_WINDOW,
    M_ROW_BGM_VOLUME, M_ROW_SE_VOLUME,  M_ROW_EXIT,       M_ROW_PHOTO,
    M_ROW_PHOTO,      M_ROW_AIM,        M_ROW_AIM,        M_ROW_MENU,
    M_ROW_MENU,       M_ROW_WINDOW,     M_ROW_WINDOW,     M_ROW_BGM_VOLUME,
    M_ROW_BGM_VOLUME, M_ROW_BGM_VOLUME, M_ROW_BGM_VOLUME, M_ROW_SE_VOLUME,
    M_ROW_SE_VOLUME,  M_ROW_SE_VOLUME,  M_ROW_SE_VOLUME,
};

static const BUTTONS_ACTION m_Actions[M_BUTTON_COUNT] = {
    BUTTONS_ACTION_photo,
    BUTTONS_ACTION_aim,
    BUTTONS_ACTION_menu,
};

static const M_SCRIPT m_ButtonDigits[M_BUTTON_COUNT] = {
    M_SCRIPT_PHOTO_TENS,
    M_SCRIPT_AIM_TENS,
    M_SCRIPT_MENU_TENS,
};

// Numbers the gamepad's buttons as the joystick's, so that the default
// bindings of both show the same numbers.
static const char *const m_GamepadButtons[] = {
    "south",
    "east",
    "start",
    "west",
    "north",
    "left_shoulder",
    "right_shoulder",
    "back",
    "guide",
    "left_stick_press",
    "right_stick_press",
};

static M_OPTIONS m_Options;

static void M_SetDigit(const int32_t script, const int32_t digit)
{
    ANM_VM *const vm = Menu_Find(script);
    if (vm != nullptr) {
        Anm_SetSprite(vm, digit + M_DIGIT_SPRITE);
    }
}

static void M_Show(const int32_t script, const bool shown)
{
    ANM_VM *const vm = Menu_Find(script);
    if (vm != nullptr) {
        vm->shown = shown;
    }
}

static void M_ShowVolume(const int32_t hundreds, const int32_t volume)
{
    M_Show(hundreds, volume >= 100);
    if (volume >= 100) {
        M_SetDigit(hundreds, volume / 100 % 10);
    }
    M_Show(hundreds + 1, volume >= 10);
    if (volume >= 10) {
        M_SetDigit(hundreds + 1, volume / 10 % 10);
    }
    M_SetDigit(hundreds + 2, volume % 10);
}

static void M_ShowWindowMode(void)
{
    const bool windowed = m_Options.windowed;
    Menu_Interrupt(
        M_SCRIPT_FULLSCREEN, windowed ? M_MODE_INACTIVE : M_MODE_ACTIVE);
    Menu_Interrupt(
        M_SCRIPT_WINDOWED, windowed ? M_MODE_ACTIVE : M_MODE_INACTIVE);
}

static void M_ShowSelection(void)
{
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        const bool selected =
            (int32_t)m_ScriptRows[i] == g_Menu->cursor.selection;
        Menu_Interrupt(M_FIRST_SCRIPT + i, (int16_t)(M_SELECT_ROW + !selected));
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

// The original has one pad, so a gamepad and a joystick button of one number
// match.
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
        size_t count =
            Host_GetBindings(0, m_Actions[row], bindings, ARRAY_SIZE(bindings));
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

static void M_CommitMapping(void)
{
    for (size_t i = 0; i < M_BUTTON_COUNT; i++) {
        const M_PAD_BUTTON *const before = &m_Options.committed.buttons[i];
        const M_PAD_BUTTON *const after = &m_Options.mapping.buttons[i];
        if (M_SameButton(before, after)) {
            continue;
        }
        if (before->bound) {
            Host_RequestUnbind(0, m_Actions[i], before->binding);
        }
        if (after->bound) {
            Host_RequestBind(0, m_Actions[i], after->binding);
        }
    }
}

static void M_ShowMapping(void)
{
    for (int32_t i = 0; i < M_BUTTON_COUNT; i++) {
        const M_PAD_BUTTON *const button = &m_Options.mapping.buttons[i];
        const int32_t number =
            button->bound ? M_PadNumber(button->binding) : -1;
        const int32_t tens = m_ButtonDigits[i];
        M_Show(tens, number >= 0);
        M_Show(tens + 1, number >= 0);
        if (number >= 0) {
            M_SetDigit(tens, number / 10);
            M_SetDigit(tens + 1, number % 10);
        }
    }
}

// Gives the button of the selected row to the pad's button that was
// pressed, and the row's old button to a row that had the pressed one.
static void M_AssignButton(const M_PAD_BUTTON button)
{
    M_PAD_BUTTON *const row =
        &m_Options.mapping.buttons[g_Menu->cursor.selection];
    for (int32_t i = 0; i < M_BUTTON_COUNT; i++) {
        M_PAD_BUTTON *const other = &m_Options.mapping.buttons[i];
        if (other != row && M_SameButton(other, &button)) {
            *other = *row;
        }
    }
    *row = button;
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_ShowMapping();
}

static void M_SetVolumes(const int32_t bgm, const int32_t se)
{
    SETTINGS settings = *g_Settings;
    settings.bgm_volume = bgm;
    settings.se_volume = se;
    Settings_Set(&settings);
}

static int32_t M_Lower(const int32_t volume)
{
    if (volume <= 0) {
        return volume;
    }
    const int32_t lower = volume - M_VOLUME_STEP;
    return lower < 0 ? 0 : lower;
}

static int32_t M_Raise(const int32_t volume)
{
    if (volume >= M_VOLUME_MAX) {
        return volume;
    }
    const int32_t higher = volume + M_VOLUME_STEP;
    return higher > M_VOLUME_MAX ? M_VOLUME_MAX : higher;
}

static void M_StepRow(const int32_t delta)
{
    const int32_t bgm = g_Settings->bgm_volume;
    const int32_t se = g_Settings->se_volume;
    switch ((M_ROW)g_Menu->cursor.selection) {
    case M_ROW_WINDOW:
        m_Options.windowed = !m_Options.windowed;
        M_ShowWindowMode();
        break;
    case M_ROW_BGM_VOLUME:
        M_SetVolumes(delta < 0 ? M_Lower(bgm) : M_Raise(bgm), se);
        M_ShowVolume(M_SCRIPT_BGM_HUNDREDS, g_Settings->bgm_volume);
        break;
    case M_ROW_SE_VOLUME:
        M_SetVolumes(bgm, delta < 0 ? M_Lower(se) : M_Raise(se));
        M_ShowVolume(M_SCRIPT_SE_HUNDREDS, g_Settings->se_volume);
        break;
    default:
        break;
    }
}

static void M_Enter(void)
{
    Menu_Push();
    Menu_Select(M_ROW_PHOTO);
    Menu_SetCount(M_ROW_COUNT);
    Menu_SetPhase(M_PHASE_ACTIVE);
    Menu_EnterSubmenu(M_HEADING_SCRIPT);
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        Menu_Spawn(M_FIRST_SCRIPT + i);
    }
    m_Options.windowed = !Host_IsFullscreen();
    m_Options.was_windowed = m_Options.windowed;
    M_ShowWindowMode();
    m_Options.mapping = M_CurrentMapping();
    m_Options.committed = m_Options.mapping;
    M_ShowMapping();
    M_ShowVolume(M_SCRIPT_BGM_HUNDREDS, g_Settings->bgm_volume);
    M_ShowVolume(M_SCRIPT_SE_HUNDREDS, g_Settings->se_volume);
}

// Goes back to the title menu, with the pad's buttons that the rows hold.
static void M_Leave(void)
{
    Menu_Pop();
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_LeaveSubmenu(M_HEADING_SCRIPT);
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        Menu_Interrupt(M_FIRST_SCRIPT + i, M_DISMISS);
    }
    M_CommitMapping();
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    if (m_Options.windowed != m_Options.was_windowed) {
        Host_RequestFullscreen(!m_Options.windowed);
    }
    Scene_Notify(SCENE_EVENT_DONE);
}

static void M_UpdateRow(void)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        M_StepRow(-1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        M_StepRow(1);
    }
    if (g_Menu->cursor.selection == M_ROW_SE_VOLUME
        && g_Menu->title_timer.current % M_PREVIEW_CALCS == 0) {
        Sound_PlayEffect(SOUND_EFFECT_SHUTTER);
    }
    // The host reports a press once, as the original assigns a held
    // button once.
    INPUT_BINDING pressed = {};
    if (Host_GetPadPress(&pressed) && M_PadNumber(pressed) >= 0
        && g_Menu->cursor.selection < M_BUTTON_COUNT) {
        M_AssignButton((M_PAD_BUTTON) { true, pressed });
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (g_Menu->cursor.selection == M_ROW_EXIT) {
            M_Leave();
        }
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (g_Menu->cursor.selection == M_ROW_EXIT) {
            M_Leave();
        } else {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        }
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Options, 0, sizeof(m_Options));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        M_Enter();
        [[fallthrough]];
    case M_PHASE_ACTIVE:
        if (g_Menu->timer.current < M_OPEN_CALCS) {
            break;
        }
        if (g_Menu->timer.current == M_OPEN_CALCS) {
            M_ShowSelection();
        }
        if (Menu_MoveCursorOnPress()) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
            M_ShowSelection();
        } else {
            M_UpdateRow();
        }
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
