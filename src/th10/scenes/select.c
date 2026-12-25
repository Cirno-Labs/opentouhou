#include "th10/scenes/select.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/screen_effect.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/color.h"

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 3
#define M_LAYER 15

// title.anm's scripts: the frame, the help lines, the difficulties of the
// main game and of Extra, the characters, the shot types of each
// character, and the practice stages with each character's portrait.
#define M_FRAME_SCRIPT 94
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
#define M_DIFFICULTY_HELP_SCRIPT 98
#define M_CHARACTER_HELP_SCRIPT 99
#define M_SHOT_HELP_SCRIPT 100
#define M_DIFFICULTY_SCRIPT 0x77
#define M_CHARACTER_SCRIPT 125
#define M_SHOT_SCRIPT 150
#define M_PRACTICE_SCRIPT 106
#define M_PRACTICE_CHARACTER_SCRIPT 107
// The children of the selects' sprites: the chosen difficulty, Extra's,
// each character's portrait and name, the clear marks and the chosen shot
// types, by character.
#define M_DIFFICULTY_CHILD 0x6d
#define M_EXTRA_CHILD 0x71
#define M_PORTRAIT_CHILD 0x79
#define M_NAME_CHILD 0x7b
#define M_CLEAR_CHILD 0x8a
#define M_SHOT_CHILD 0x7e
// ascii.anm's script of the frame behind the selects.
#define M_ASCII_FRAME_SCRIPT 8
#define M_LOADING_SCRIPT 6

#define M_ENTRY_OPENED 0x11
#define M_ENTRY_SHOWN 7
#define M_CHOSEN 6
#define M_BACK 8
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

// Names the phases of each select.
typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_ACTIVE = 2,
    M_PHASE_CONFIRM = 3,
    M_PHASE_CANCEL = 4,
} M_PHASE;

typedef struct {
    ANM_ID frame; // ascii.anm's frame
    // The practice stage at the cursor when the select last closed, kept
    // from one select to the next.
    int32_t practice_stage;
} M_SELECT;

// Holds the two other shot types of each shot type, in the order that the
// Extra select moves the cursor to them.
static const int32_t m_OtherShotTypes[SHOT_TYPE_COUNT][2] = {
    { 1, 2 },
    { 0, 2 },
    { 0, 1 },
};

static M_SELECT m_Select;

static void M_InterruptChild(
    const int32_t parent, const int32_t script, const int16_t interrupt)
{
    ANM_VM *const vm = Menu_FindChild(parent, script);
    if (vm != nullptr) {
        Anm_Interrupt(vm->id, interrupt);
    }
}

// Hides a clear mark, with its children unless it is a child itself.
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

// Starts the sprite of script anew and shows the entry at the cursor.
static void M_RestartSprite(const int32_t script)
{
    Menu_Release(script);
    Menu_Spawn(script);
    Menu_InterruptNow(script, M_RESTART);
    Menu_Interrupt(
        script, (int16_t)(g_Menu->cursor.selection + M_ENTRY_OPENED));
}

static void M_ShowEntry(const int32_t script)
{
    Menu_InterruptNow(script, M_RESTART);
    Menu_Interrupt(script, (int16_t)(g_Menu->cursor.selection + M_ENTRY_SHOWN));
}

static bool M_IsExtra(void)
{
    return g_Session->run.difficulty >= DIFFICULTY_EXTRA;
}

// Starts stage, from 1 to 6 or SCENE_STAGE_EXTRA.
static void M_Launch(const int32_t stage)
{
    Menu_Push();
    Menu_SetScreen(MENU_SCREEN_LEAVE);
    Sound_FadeOutMusic(6.0f);
    SCENE_EVENT_START_ARGS args = {};
    args.kind = SCENE_EVENT_START_GAME;
    args.stage = stage;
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
        Menu_SetCount(M_IsExtra() ? 1 : DIFFICULTY_EXTRA);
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
        if (!M_IsExtra() && Menu_MoveCursor()) {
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
                : g_Menu->cursor.selection + M_DIFFICULTY_CHILD;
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
                Session_SetDifficulty(g_Menu->cursor.selection);
            }
            Menu_Push();
            Menu_SetCount(CHARACTER_COUNT);
            Menu_Select(g_Session->run.character);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(M_DIFFICULTY_HELP_SCRIPT);
            Menu_Interrupt(M_LEFT_SCRIPT, M_BACK);
            Menu_Interrupt(M_RIGHT_SCRIPT, M_BACK);
            Menu_Release(M_FRAME_SCRIPT);
            Anm_Interrupt(m_Select.frame, 1);
            Menu_SetScreen(MENU_SCREEN_MAIN);
            const int32_t difficulty = M_IsExtra() //
                ? g_Menu->saved_difficulty
                : g_Menu->cursor.selection;
            Session_SetDifficulty(difficulty);
            Menu_Pop();
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
}

// Disables a character in Extra when none of its shot types cleared the
// game, moving the cursor to the other one.
static void M_LockCharacters(void)
{
    for (int32_t c = 0; c < CHARACTER_COUNT; c++) {
        const bool *const cleared = g_Progress->settings.cleared[c];
        if (cleared[0] || cleared[1] || cleared[2]) {
            continue;
        }
        if (g_Menu->cursor.selection == c) {
            Menu_Select(CHARACTER_COUNT - 1 - c);
        }
        Menu_Disable(c);
    }
}

static void M_UpdateCharacter(void)
{
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(CHARACTER_COUNT);
        if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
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
        if (Menu_MoveCursorLR()) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowEntry(M_CHARACTER_SCRIPT);
        }
        const int32_t chosen = g_Menu->cursor.selection;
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
            Menu_SetScreen(MENU_SCREEN_SHOT_TYPE);
            const int32_t character = g_Menu->cursor.selection;
            const int32_t previous = g_Session->run.character;
            Session_SetCharacter(character);
            Menu_Push();
            Menu_SetCount(SHOT_TYPE_COUNT);
            Menu_Select(previous != character ? 0 : g_Session->run.shot_type);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(M_CHARACTER_SCRIPT);
            Menu_Release(M_CHARACTER_HELP_SCRIPT);
            Menu_SetScreen(MENU_SCREEN_DIFFICULTY);
            Session_SetCharacter(g_Menu->cursor.selection);
            Menu_Pop();
        }
        break;
    }
}

// Disables the shot types in Extra that did not clear the game, moving
// the cursor off them: to the first other that cleared, else to the last
// other.
static void M_LockShotTypes(void)
{
    const bool *const cleared =
        g_Progress->settings.cleared[g_Session->run.character];
    for (int32_t s = 0; s < SHOT_TYPE_COUNT; s++) {
        if (cleared[s]) {
            continue;
        }
        if (g_Menu->cursor.selection == s) {
            const int32_t *const other = m_OtherShotTypes[s];
            Menu_Select(cleared[other[0]] ? other[0] : other[1]);
        }
        Menu_Disable(s);
    }
}

static void M_UpdateShotType(void)
{
    const int32_t character = g_Session->run.character;
    const int32_t script = M_SHOT_SCRIPT + character;
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(SHOT_TYPE_COUNT);
        if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
            M_LockShotTypes();
        }
        Menu_Spawn(M_SHOT_HELP_SCRIPT);
        M_RestartSprite(script);
        Menu_SetPhase(M_PHASE_OPEN);
        for (int32_t s = 0; s < SHOT_TYPE_COUNT; s++) {
            const SCORE_RECORD *const record = Progress_GetRecord(character, s);
            if (record->clears[g_Session->run.difficulty] == 0) {
                M_HideChild(
                    script, character * SHOT_TYPE_COUNT + M_CLEAR_CHILD + s);
            }
        }
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 6) {
            Menu_SetPhase(M_PHASE_ACTIVE);
        }
        break;
    case M_PHASE_ACTIVE:
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowEntry(script);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_CANCEL);
            Sound_PlayEffect(M_SE_CANCEL);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            Menu_SetPhase(M_PHASE_CONFIRM);
            Sound_PlayEffect(M_SE_OK);
            const int32_t child = g_Menu->cursor.selection
                + character * 2 * SHOT_TYPE_COUNT + M_SHOT_CHILD;
            M_InterruptChild(script, child, M_CHOSEN);
        }
        break;
    case M_PHASE_CONFIRM:
        if (g_Menu->timer.current == M_LOADING_CALC) {
            if (!g_Session->run.practice) {
                Ascii_StartLoadingSprite(
                    M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
                ScreenEffect_StartLoadingFade();
            } else {
                Session_SetShotType(g_Menu->cursor.selection);
                Menu_Push();
                Menu_Release(M_SHOT_HELP_SCRIPT);
                Menu_SetScreen(MENU_SCREEN_PRACTICE_STAGE);
                break;
            }
        }
        if (g_Menu->timer.current >= M_LAUNCH_CALCS) {
            Session_SetShotType(g_Menu->cursor.selection);
            M_Launch(M_IsExtra() ? SCENE_STAGE_EXTRA : 1);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(script);
            Menu_Release(M_SHOT_HELP_SCRIPT);
            Menu_SetScreen(MENU_SCREEN_CHARACTER);
            Menu_Pop();
        }
        break;
    }
}

static void M_UpdatePracticeStage(void)
{
    const int32_t portrait =
        M_PRACTICE_CHARACTER_SCRIPT + g_Session->run.character;
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(PRACTICE_STAGE_COUNT);
        Menu_Select(m_Select.practice_stage);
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
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
        }
        const int32_t stage = g_Menu->cursor.selection;
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_CANCEL);
            Sound_PlayEffect(M_SE_CANCEL);
            m_Select.practice_stage = stage;
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            const SCORE_RECORD *const record = Progress_GetRecord(
                g_Session->run.character, g_Session->run.shot_type);
            if (!record->practice[g_Session->run.difficulty][stage].open) {
                Sound_PlayEffect(M_SE_LOCKED);
            } else {
                Menu_SetPhase(M_PHASE_CONFIRM);
                Sound_PlayEffect(M_SE_OK);
            }
            m_Select.practice_stage = stage;
            Session_SetPracticeLives(Buttons_GetDigit());
        }
        break;
    }
    case M_PHASE_CONFIRM:
        if (g_Menu->timer.current == M_LOADING_CALC) {
            Ascii_StartLoadingSprite(
                M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
            ScreenEffect_StartLoadingFade();
        }
        if (g_Menu->timer.current >= M_LAUNCH_CALCS) {
            M_Launch(g_Menu->cursor.selection + 1);
        }
        break;
    case M_PHASE_CANCEL:
        if (g_Menu->timer.current >= 6) {
            Menu_Release(M_PRACTICE_SCRIPT);
            Menu_Release(portrait);
            Menu_SetScreen(MENU_SCREEN_SHOT_TYPE);
            Menu_Pop();
        }
        break;
    }
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    switch (g_Menu->screen) {
    case MENU_SCREEN_DIFFICULTY:
        M_UpdateDifficulty();
        break;
    case MENU_SCREEN_CHARACTER:
        M_UpdateCharacter();
        break;
    case MENU_SCREEN_SHOT_TYPE:
        M_UpdateShotType();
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
    if (stage != g_Menu->cursor.selection) {
        return M_COLOR_ROW;
    }
    if (!open) {
        return M_COLOR_LOCKED;
    }
    const bool blink =
        g_Menu->phase == M_PHASE_CONFIRM && g_Menu->timer.current % 4 >= 2;
    return blink ? M_COLOR_BLINK : M_COLOR_PICKED;
}

// Queues the six practice stages beside the character's portrait, each
// with its best practice score once it is open, from the 10th calc in
// which the cursor moves; the stage at the cursor blinks after the confirm.
static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_PRACTICE_STAGE
        || (g_Menu->phase != M_PHASE_ACTIVE && g_Menu->phase != M_PHASE_CONFIRM)
        || (g_Menu->phase == M_PHASE_ACTIVE
            && g_Menu->timer.current < M_PRACTICE_ROWS_CALCS)) {
        return;
    }
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->run.character, g_Session->run.shot_type);
    const PRACTICE_SCORE *const scores =
        record->practice[g_Session->run.difficulty];
    VEC3 pos = { M_PRACTICE_REIMU_X, M_PRACTICE_Y, 0.0f };
    if (g_Session->run.character != 0) {
        pos.x = M_PRACTICE_MARISA_X;
    }
    Ascii_SetShadow(true);
    for (int32_t stage = 0; stage < PRACTICE_STAGE_COUNT; stage++) {
        const char *const name = g_Strings[STRING_STAGE_1 + stage];
        Ascii_SetColor(M_PracticeColor(stage, scores[stage].open));
        if (scores[stage].open) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_PRACTICE_SCORE], name,
                scores[stage].score);
        } else {
            Ascii_AddFormat(pos, g_Strings[STRING_PRACTICE_SCORE_EMPTY], name);
        }
        pos.y += M_PRACTICE_ROW_HEIGHT;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetShadow(false);
}

// Sends the frame of ascii.anm its interrupt 1 when the scene ends for
// the game, as the original's title does as it ends (0x0042CB60): the
// frame's leaves fade out over the loading screen. A scene that returns
// to the title has sent it already.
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
