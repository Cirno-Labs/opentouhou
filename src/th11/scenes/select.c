#include "th11/scenes/select.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/scenes/title.h"
#include "th11/screen_effect.h"
#include "th11/sound.h"

#include "core/base/color.h"

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 54
#define M_LAYER 22

#define M_FRAME_SCRIPT 92
#define M_DIFFICULTY_HELP_SCRIPT 96
#define M_CHARACTER_HELP_SCRIPT 97
#define M_PARTNER_HELP_SCRIPT 98
#define M_DIFFICULTY_SCRIPT 117
#define M_CHARACTER_SCRIPT 123
#define M_PARTNER_SCRIPT 142
#define M_PRACTICE_SCRIPT 104
#define M_PRACTICE_CHARACTER_SCRIPT 105
#define M_DIFFICULTY_CHILD 107
#define M_EXTRA_CHILD 111
#define M_PORTRAIT_CHILD 119
#define M_NAME_CHILD 121
#define M_CLEAR_CHILD 136
#define M_PARTNER_CHILD 124
#define M_ASCII_FRAME_SCRIPT 18
#define M_LOADING_SCRIPT 16

#define M_ENTRY_OPENED 0x11
#define M_ENTRY_SHOWN 7
#define M_CHOSEN 6
#define M_RESTART 3

#define M_SE_OK 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12
#define M_SE_LOCKED 0x25

#define M_LAUNCH_CALCS 40
#define M_LOADING_CALC 10

#define M_PRACTICE_ROWS_CALCS 10
#define M_PRACTICE_REIMU_X 168.0f
#define M_PRACTICE_MARISA_X 296.0f
#define M_PRACTICE_Y 216.0f
#define M_PRACTICE_ROW_HEIGHT 18.0f
#define M_COLOR_PICKED COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_COLOR_BLINK COLOR_ARGB(0xff, 0x00, 0x00, 0x00)
#define M_COLOR_LOCKED COLOR_ARGB(0xff, 0xdf, 0xdf, 0xdf)
#define M_COLOR_ROW COLOR_ARGB(0xff, 0x80, 0x80, 0x80)

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_ACTIVE = 2,
    M_PHASE_CONFIRM = 3,
    M_PHASE_CANCEL = 4,
} M_PHASE;

typedef struct {
    // Holds the frame sprite of ascii.anm.
    ANM_ID frame;
} M_SELECT;

static const char *const m_StageNames[] = {
    "Stage 1", "Stage 2", "Stage 3", "Stage 4", "Stage 5", "Stage 6",
};

static const int32_t m_OtherPartners[SCORE_PARTNER_COUNT][2] = {
    { 1, 2 },
    { 0, 2 },
    { 0, 1 },
};

static M_SELECT m_Select;

static bool M_MoveCursor(const bool horizontal)
{
    const int32_t previous = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    if (Buttons_IsRepeated(horizontal ? BUTTONS_MASK_left : BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
    }
    if (Buttons_IsRepeated(
            horizontal ? BUTTONS_MASK_right : BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
    }
    return previous != g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
}

static void M_SetDifficulty(const int32_t difficulty)
{
    MENU_CHOICES choices = *g_MenuChoices;
    choices.difficulty = difficulty;
    Menu_SetChoices(&choices);
}

static void M_SetCharacter(const int32_t character)
{
    MENU_CHOICES choices = *g_MenuChoices;
    choices.character = character;
    Menu_SetChoices(&choices);
}

static void M_SetPartner(const int32_t partner)
{
    MENU_CHOICES choices = *g_MenuChoices;
    choices.partner = partner;
    choices.saved_partner = partner;
    Menu_SetChoices(&choices);
}

static void M_InterruptChild(
    const int32_t parent, const int32_t script, const int16_t interrupt)
{
    ANM_VM *const vm = Menu_FindChild(parent, script);
    if (vm != nullptr) {
        Anm_Interrupt(vm->id, interrupt);
    }
}

static void M_HideChild(const int32_t parent, const int32_t script)
{
    ANM_VM *const vm = Menu_FindChild(parent, script);
    if (vm == nullptr) {
        return;
    }
    vm->shown = false;
    if (vm->prev_child != nullptr) {
        return;
    }
    for (ANM_VM *child = vm->next_child; child != nullptr;
         child = child->next_child) {
        child->shown = false;
    }
}

static void M_RestartSprite(const int32_t script)
{
    Menu_Release(script);
    Menu_Spawn(script);
    Menu_InterruptNow(script, M_RESTART);
    Menu_Interrupt(
        script,
        (int16_t)(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                  + M_ENTRY_OPENED));
}

static void M_ShowEntry(const int32_t script)
{
    Menu_InterruptNow(script, M_RESTART);
    Menu_Interrupt(
        script,
        (int16_t)(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                  + M_ENTRY_SHOWN));
}

static bool M_IsExtra(void)
{
    return g_MenuChoices->difficulty >= SCORE_DIFFICULTY_EXTRA;
}

static void M_Launch(const int32_t stage)
{
    Menu_Push(MENU_CURSOR_PRIMARY);
    Menu_SetScreen(MENU_SCREEN_LAUNCH_STAGE);
    Sound_FadeOutMusic(6.0f);
    SCENE_EVENT_START_ARGS args = {};
    args.kind = SCENE_EVENT_START_GAME;
    args.stage = stage;
    args.character = g_MenuChoices->character;
    args.partner = g_MenuChoices->partner;
    args.difficulty = g_MenuChoices->difficulty;
    args.practice = g_MenuChoices->practice;
    args.practice_shortcut = g_MenuChoices->practice_shortcut;
    Scene_NotifyWith(SCENE_EVENT_START, &args, sizeof(args));
}

static void M_UpdateDifficulty(void)
{
    const int32_t script = M_DIFFICULTY_SCRIPT + (M_IsExtra() ? 1 : 0);
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        if (!Menu_IsShown(M_FRAME_SCRIPT)) {
            Menu_Spawn(M_FRAME_SCRIPT);
            m_Select.frame = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT,
                M_LAYER);
        }
        Menu_SetCount(
            MENU_CURSOR_PRIMARY, M_IsExtra() ? 1 : SCORE_DIFFICULTY_EXTRA);
        M_SetDifficulty(g_MenuChoices->preferred_difficulty);
        M_RestartSprite(script);
        Menu_Spawn(M_DIFFICULTY_HELP_SCRIPT);
        Menu_SetPhase(M_PHASE_OPEN);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 6) {
            Menu_SetPhase(M_PHASE_ACTIVE);
        }
        break;
    case M_PHASE_ACTIVE:
        if (!M_IsExtra() && M_MoveCursor(false)) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowEntry(script);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_CANCEL);
            Sound_PlayEffect(M_SE_CANCEL);
            Menu_Release(script);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            Menu_Interrupt(script, M_CHOSEN);
            const int32_t child = M_IsExtra()
                ? M_EXTRA_CHILD
                : g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                    + M_DIFFICULTY_CHILD;
            M_InterruptChild(script, child, 2);
            Menu_SetPhase(M_PHASE_CONFIRM);
            Sound_PlayEffect(M_SE_OK);
        }
        break;
    case M_PHASE_CONFIRM:
        if (g_Menu->timer.current >= 14) {
            Menu_Release(M_DIFFICULTY_HELP_SCRIPT);
            Menu_SetScreen(MENU_SCREEN_CHARACTER);
            if (!M_IsExtra()) {
                M_SetDifficulty(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection);
            }
            Menu_Push(MENU_CURSOR_PRIMARY);
            Menu_SetCount(MENU_CURSOR_PRIMARY, SCORE_CHARACTER_COUNT);
            MENU_CHOICES choices = *g_MenuChoices;
            choices.preferred_difficulty = choices.difficulty;
            choices.character = choices.saved_character;
            Menu_SetChoices(&choices);
            Menu_SetClamp(MENU_CURSOR_PRIMARY, false);
            Menu_Select(MENU_CURSOR_PRIMARY, choices.saved_character);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(M_DIFFICULTY_HELP_SCRIPT);
            Menu_Release(M_FRAME_SCRIPT);
            Anm_Interrupt(m_Select.frame, 1);
            Menu_SetScreen(MENU_SCREEN_MAIN);
            const int32_t difficulty = M_IsExtra()
                ? g_MenuChoices->saved_difficulty
                : g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
            M_SetDifficulty(difficulty);
            MENU_CHOICES choices = *g_MenuChoices;
            choices.preferred_difficulty = difficulty;
            Menu_SetChoices(&choices);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
}

static void M_LockCharacters(void)
{
    for (int32_t c = 0; c < SCORE_CHARACTER_COUNT; c++) {
        const uint8_t *const cleared = g_Progress->settings.cleared[c];
        if (((cleared[0] | cleared[1] | cleared[2]) & SCORE_ENDING_NORMAL_CLEAR)
            != 0) {
            continue;
        }
        if (g_Menu->cursors[MENU_CURSOR_PRIMARY].selection == c) {
            Menu_Select(MENU_CURSOR_PRIMARY, SCORE_CHARACTER_COUNT - 1 - c);
        }
        Menu_Disable(MENU_CURSOR_PRIMARY, c);
    }
}

static void M_UpdateCharacter(void)
{
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(MENU_CURSOR_PRIMARY, SCORE_CHARACTER_COUNT);
        if (g_MenuChoices->difficulty == SCORE_DIFFICULTY_EXTRA) {
            M_LockCharacters();
        }
        Menu_Spawn(M_CHARACTER_HELP_SCRIPT);
        M_RestartSprite(M_CHARACTER_SCRIPT);
        Menu_SetPhase(M_PHASE_OPEN);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 6) {
            Menu_SetPhase(M_PHASE_ACTIVE);
        }
        break;
    case M_PHASE_ACTIVE: {
        if (M_MoveCursor(true)) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowEntry(M_CHARACTER_SCRIPT);
        }
        const int32_t chosen = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_CANCEL);
            Sound_PlayEffect(M_SE_CANCEL);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_InterruptChild(
                M_CHARACTER_SCRIPT, chosen + M_PORTRAIT_CHILD, M_CHOSEN);
            M_InterruptChild(
                M_CHARACTER_SCRIPT, chosen + M_NAME_CHILD, M_CHOSEN);
            M_InterruptChild(
                M_CHARACTER_SCRIPT, M_PORTRAIT_CHILD + 1 - chosen, 1);
            M_InterruptChild(M_CHARACTER_SCRIPT, M_NAME_CHILD + 1 - chosen, 1);
            Sound_PlayEffect(M_SE_OK);
            Menu_SetPhase(M_PHASE_CONFIRM);
        }
        break;
    }
    case M_PHASE_CONFIRM:
        if (g_Menu->timer.current >= 14) {
            Menu_Release(M_CHARACTER_HELP_SCRIPT);
            Menu_SetScreen(MENU_SCREEN_PARTNER);
            const int32_t character =
                g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
            const int32_t previous = g_MenuChoices->character;
            M_SetCharacter(character);
            Menu_Push(MENU_CURSOR_PRIMARY);
            Menu_SetCount(MENU_CURSOR_PRIMARY, SCORE_PARTNER_COUNT);
            MENU_CHOICES choices = *g_MenuChoices;
            choices.saved_character = character;
            if (previous != character) {
                choices.saved_partner = 0;
                Menu_Select(MENU_CURSOR_PRIMARY, 0);
            } else {
                choices.partner = choices.saved_partner;
                Menu_Select(MENU_CURSOR_PRIMARY, choices.saved_partner);
            }
            Menu_SetChoices(&choices);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(M_CHARACTER_SCRIPT);
            Menu_Release(M_CHARACTER_HELP_SCRIPT);
            Menu_SetScreen(MENU_SCREEN_DIFFICULTY);
            M_SetCharacter(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection);
            MENU_CHOICES choices = *g_MenuChoices;
            choices.saved_character = choices.character;
            Menu_SetChoices(&choices);
            Menu_Pop(MENU_CURSOR_PRIMARY);
        }
        break;
    }
}

static void M_LockPartners(void)
{
    const uint8_t *const cleared =
        g_Progress->settings.cleared[g_MenuChoices->character];
    for (int32_t partner = 0; partner < SCORE_PARTNER_COUNT; partner++) {
        if ((cleared[partner] & SCORE_ENDING_NORMAL_CLEAR) != 0) {
            continue;
        }
        if (g_Menu->cursors[MENU_CURSOR_PRIMARY].selection == partner) {
            const int32_t *const other = m_OtherPartners[partner];
            Menu_Select(
                MENU_CURSOR_PRIMARY,
                (cleared[other[0]] & SCORE_ENDING_NORMAL_CLEAR) != 0
                    ? other[0]
                    : other[1]);
        }
        Menu_Disable(MENU_CURSOR_PRIMARY, partner);
    }
}

static void M_UpdatePartner(void)
{
    const int32_t character = g_MenuChoices->character;
    const int32_t script = M_PARTNER_SCRIPT + character;
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(MENU_CURSOR_PRIMARY, SCORE_PARTNER_COUNT);
        if (g_MenuChoices->difficulty == SCORE_DIFFICULTY_EXTRA) {
            M_LockPartners();
        }
        Menu_Spawn(M_PARTNER_HELP_SCRIPT);
        M_RestartSprite(script);
        Menu_SetPhase(M_PHASE_OPEN);
        for (int32_t partner = 0; partner < SCORE_PARTNER_COUNT; partner++) {
            const SCORE_RECORD *const record =
                Progress_GetRecord(character, partner);
            if (record->clears[g_MenuChoices->difficulty] == 0) {
                M_HideChild(
                    script,
                    character * SCORE_PARTNER_COUNT + M_CLEAR_CHILD + partner);
            }
        }
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 6) {
            Menu_SetPhase(M_PHASE_ACTIVE);
        }
        break;
    case M_PHASE_ACTIVE:
        if (M_MoveCursor(false)) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowEntry(script);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_CANCEL);
            Sound_PlayEffect(M_SE_CANCEL);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            Menu_SetPhase(M_PHASE_CONFIRM);
            Sound_PlayEffect(M_SE_OK);
            const int32_t child = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                + character * 2 * SCORE_PARTNER_COUNT + M_PARTNER_CHILD;
            M_InterruptChild(script, child, M_CHOSEN);
        }
        break;
    case M_PHASE_CONFIRM:
        if (g_Menu->timer.current == M_LOADING_CALC) {
            if (!g_MenuChoices->practice) {
                Ascii_StartLoadingSprite(
                    M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
                ScreenEffect_FadeOut(61, 32, 0);
            } else {
                M_SetPartner(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection);
                Menu_Push(MENU_CURSOR_PRIMARY);
                Menu_Release(M_PARTNER_HELP_SCRIPT);
                Menu_SetScreen(MENU_SCREEN_PRACTICE_STAGE);
                break;
            }
        }
        if (g_Menu->timer.current >= M_LAUNCH_CALCS) {
            M_SetPartner(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection);
            M_Launch(M_IsExtra() ? 7 : 1);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            M_SetPartner(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection);
            Menu_Release(script);
            Menu_Release(M_PARTNER_HELP_SCRIPT);
            Menu_SetScreen(MENU_SCREEN_CHARACTER);
            Menu_Pop(MENU_CURSOR_PRIMARY);
        }
        break;
    }
}

static void M_UpdatePracticeStage(void)
{
    const int32_t portrait =
        M_PRACTICE_CHARACTER_SCRIPT + g_MenuChoices->character;
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(MENU_CURSOR_PRIMARY, PRACTICE_STAGE_COUNT);
        Menu_Select(MENU_CURSOR_PRIMARY, g_MenuChoices->practice_stage);
        Menu_Spawn(M_PRACTICE_SCRIPT);
        Menu_Spawn(portrait);
        Menu_SetPhase(M_PHASE_OPEN);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 10) {
            Menu_SetPhase(M_PHASE_ACTIVE);
        }
        break;
    case M_PHASE_ACTIVE: {
        if (M_MoveCursor(false)) {
            Sound_PlayEffect(M_SE_MOVE);
        }
        const int32_t stage = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_CANCEL);
            Sound_PlayEffect(M_SE_CANCEL);
            MENU_CHOICES choices = *g_MenuChoices;
            choices.practice_stage = stage;
            Menu_SetChoices(&choices);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            const SCORE_RECORD *const record = Progress_GetRecord(
                g_MenuChoices->character, g_MenuChoices->partner);
            if (!record->practice[g_MenuChoices->difficulty][stage].open) {
                Sound_PlayEffect(M_SE_LOCKED);
            } else {
                Menu_SetPhase(M_PHASE_CONFIRM);
                Sound_PlayEffect(M_SE_OK);
            }
            MENU_CHOICES choices = *g_MenuChoices;
            choices.practice_stage = stage;
            Menu_SetChoices(&choices);
            choices = *g_MenuChoices;
            choices.practice_shortcut = Buttons_GetDigit();
            Menu_SetChoices(&choices);
        }
        break;
    }
    case M_PHASE_CONFIRM:
        if (g_Menu->timer.current == M_LOADING_CALC) {
            Ascii_StartLoadingSprite(
                M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
            ScreenEffect_FadeOut(57, 32, 0);
        }
        if (g_Menu->timer.current >= M_LAUNCH_CALCS) {
            M_Launch(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection + 1);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(M_PRACTICE_SCRIPT);
            Menu_Release(portrait);
            Menu_SetScreen(MENU_SCREEN_PARTNER);
            Menu_Pop(MENU_CURSOR_PRIMARY);
        }
        break;
    }
}

static RESULT M_Begin(const SCENE from)
{
    m_Select.frame = 0;
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    Title_UpdateTimers();
    switch (g_Menu->screen) {
    case MENU_SCREEN_DIFFICULTY:
        M_UpdateDifficulty();
        break;
    case MENU_SCREEN_CHARACTER:
        M_UpdateCharacter();
        break;
    case MENU_SCREEN_PARTNER:
        M_UpdatePartner();
        break;
    case MENU_SCREEN_PRACTICE_STAGE:
        M_UpdatePracticeStage();
        break;
    default:
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static uint32_t M_PracticeColor(const int32_t stage, const bool open)
{
    if (stage != g_Menu->cursors[MENU_CURSOR_PRIMARY].selection) {
        return M_COLOR_ROW;
    }
    if (!open) {
        return M_COLOR_LOCKED;
    }
    const bool blink =
        g_Menu->phase == M_PHASE_CONFIRM && g_Menu->timer.current % 4 >= 2;
    return blink ? M_COLOR_BLINK : M_COLOR_PICKED;
}

static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_PRACTICE_STAGE
        || (g_Menu->phase != M_PHASE_ACTIVE && g_Menu->phase != M_PHASE_CONFIRM)
        || (g_Menu->phase == M_PHASE_ACTIVE
            && g_Menu->timer.current < M_PRACTICE_ROWS_CALCS)) {
        return;
    }
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_MenuChoices->character, g_MenuChoices->partner);
    const PRACTICE_SCORE *const scores =
        record->practice[g_MenuChoices->difficulty];
    VEC3 pos = { M_PRACTICE_REIMU_X, M_PRACTICE_Y, 0.0f };
    if (g_MenuChoices->character != 0) {
        pos.x = M_PRACTICE_MARISA_X;
    }
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetShadow(true);
    for (int32_t stage = 0; stage < PRACTICE_STAGE_COUNT; stage++) {
        const char *const name = m_StageNames[stage];
        Ascii_SetColor(M_PracticeColor(stage, scores[stage].open));
        if (scores[stage].open) {
            Ascii_AddFormat(pos, "%s  %.8d0", name, scores[stage].score);
        } else {
            Ascii_AddFormat(pos, "%s  ---------", name);
        }
        pos.y += M_PRACTICE_ROW_HEIGHT;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetShadow(false);
}

static void M_End(const SCENE next)
{
    if (next != SCENE_NONE) {
        Anm_Interrupt(m_Select.frame, 1);
        m_Select.frame = 0;
    }
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
