#include "th10/scenes/replays.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/menu.h"
#include "th10/saves.h"
#include "th10/screen_effect.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/color.h"
#include "core/base/utils.h"

#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 3
#define M_LAYER 15

// title.anm's scripts: the frame of the title's menus, the replay menu and
// the arrows beside the title menu; ascii.anm's script under the frame.
#define M_FRAME_SCRIPT 94
#define M_MENU_SCRIPT 101
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
#define M_ASCII_FRAME_SCRIPT 8

#define M_ARROWS_RETURN 8

#define M_LOADING_SCRIPT 6

#define M_SE_OK 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12

#define M_STAGE_ROWS 7
#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 6
#define M_STAGE_INPUT_CALCS 15
#define M_LOADING_CALC 2
#define M_LAUNCH_CALCS 32
#define M_ROW_X 58.0f
#define M_ROW_Y 80.0f
#define M_ROW_HEIGHT 15.0f
#define M_PICKED_X 80.0f
#define M_PICKED_Y 80.0f
#define M_PICKED_SLIDE_CALCS 10
#define M_STAGE_X 220.0f
#define M_STAGE_Y 128.0f
#define M_STAGE_HEIGHT 18.0f
#define M_COLOR_SELECTED COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_COLOR_ROW COLOR_ARGB(0xff, 0x80, 0x80, 0x80)

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_SLOTS = 2,
    M_PHASE_LAUNCH = 3,
    M_PHASE_STAGES = 4,
    M_PHASE_LEAVE = 5,
} M_PHASE;

typedef struct {
    ANM_ID ascii_frame;
    int32_t picked; // the slot whose stages show
    int32_t stage; // the stage row picked, from 0
} M_REPLAYS;

static M_REPLAYS m_Replays;

// Holds the slot launched last, where the cursor opens next time.
static int32_t m_LastSlot;

// Holds the label of each stage row, Stage 1 to Extra.
static const STRING m_StageLabels[M_STAGE_ROWS] = {
    STRING_STAGE_1, STRING_STAGE_2, STRING_STAGE_3,          STRING_STAGE_4,
    STRING_STAGE_5, STRING_STAGE_6, STRING_DIFFICULTY_EXTRA,
};

static RESULT M_Init(void)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    m_LastSlot = 0;
    return OK;
}

static void M_Open(void)
{
    Menu_SetCount(SAVED_REPLAY_SLOT_COUNT);
    Menu_Select(m_LastSlot);
    m_LastSlot = 0;
    Saves_RequestReplayScan();
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Replays.ascii_frame = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_MENU_SCRIPT);
    Menu_SetPhase(M_PHASE_OPEN);
}

// Returns to the title menu.
static void M_Close(void)
{
    Menu_Release(M_MENU_SCRIPT);
    Menu_Interrupt(M_LEFT_SCRIPT, M_ARROWS_RETURN);
    Menu_Interrupt(M_RIGHT_SCRIPT, M_ARROWS_RETURN);
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Replays.ascii_frame, 1);
    m_Replays.ascii_frame = 0;
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

// Shows the stages of the replay at the cursor, the ones it lacks
// skipped, with the cursor on the first one it holds.
static void M_OpenStages(void)
{
    m_Replays.picked = g_Menu->cursor.selection;
    const REPLAY_SUMMARY *const summary =
        &Saves_GetSlot(m_Replays.picked)->summary;
    Menu_SetPhase(M_PHASE_STAGES);
    Menu_Push();
    Sound_PlayEffect(M_SE_OK);
    Menu_SetCount(M_STAGE_ROWS);
    Menu_Select(0);
    for (int32_t row = 0; row < M_STAGE_ROWS; row++) {
        if (!summary->stages[row + 1]) {
            Menu_Disable(row);
        }
    }
    Menu_MoveCursorBy(-1);
    Menu_MoveCursorBy(1);
}

// Starts the picked replay from the picked stage.
static void M_Launch(void)
{
    const SAVED_REPLAY *const replay = Saves_GetSlot(m_Replays.picked);
    Menu_SetScreen(MENU_SCREEN_LEAVE);
    Sound_FadeOutMusic(6.0f);
    Session_SetCharacter(replay->summary.character);
    Session_SetShotType(replay->summary.shot_type);
    Session_SetDifficulty(replay->summary.difficulty);
    m_LastSlot = m_Replays.picked;
    SCENE_EVENT_START_ARGS args = {};
    args.kind = SCENE_EVENT_START_REPLAY;
    args.stage = m_Replays.stage + 1;
    static_assert(sizeof(args.replay_path) >= SAVED_REPLAY_PATH_SIZE);
    memcpy(args.replay_path, replay->path, sizeof(replay->path));
    Scene_NotifyWith(SCENE_EVENT_START, &args, sizeof(args));
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAYS) {
        return CHAIN_CONTINUE;
    }
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        M_Open();
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_SLOTS);
        }
        break;
    case M_PHASE_SLOTS:
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_LEAVE);
            Sound_PlayEffect(M_SE_CANCEL);
        } else if (
            Buttons_IsPressed(BUTTONS_MASK_ok)
            && Saves_GetSlot(g_Menu->cursor.selection)->valid) {
            M_OpenStages();
        }
        break;
    case M_PHASE_STAGES:
        if (g_Menu->timer.current < M_STAGE_INPUT_CALCS) {
            break;
        }
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_Pop();
            Menu_SetPhase(M_PHASE_SLOTS);
            Sound_PlayEffect(M_SE_CANCEL);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            m_Replays.stage = g_Menu->cursor.selection;
            Menu_SetPhase(M_PHASE_LAUNCH);
        }
        break;
    case M_PHASE_LAUNCH:
        if (g_Menu->timer.current == M_LOADING_CALC) {
            ScreenEffect_StartLoadingFade();
            Ascii_StartLoadingSprite(
                M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
        }
        if (g_Menu->timer.current >= M_LAUNCH_CALCS) {
            M_Launch();
        }
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            M_Close();
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static const char *M_ShotName(const REPLAY_SUMMARY *const summary)
{
    const int32_t shot =
        summary->character * SHOT_TYPE_COUNT + summary->shot_type;
    const int32_t last = STRING_SHOT_TYPE_MARISA_C - STRING_SHOT_TYPE_REIMU_A;
    return g_Strings[STRING_SHOT_TYPE_REIMU_A + CLAMP(shot, 0, last)];
}

static const char *M_DifficultyName(const REPLAY_SUMMARY *const summary)
{
    const int32_t last = STRING_DIFFICULTY_EXTRA - STRING_DIFFICULTY_EASY;
    const int32_t difficulty = CLAMP(summary->difficulty, 0, last);
    return g_Strings[STRING_DIFFICULTY_EASY + difficulty];
}

static const char *M_StageName(const REPLAY_SUMMARY *const summary)
{
    const int32_t last = STRING_STAGE_SHORT_ALL - STRING_STAGE_SHORT_TEST;
    const int32_t stage = CLAMP(summary->last_stage, 0, last);
    return g_Strings[STRING_STAGE_SHORT_TEST + stage];
}

// Queues the row of the replay in slot at pos.
static void M_AddReplayRow(const VEC3 pos, const int32_t slot)
{
    const SAVED_REPLAY *const replay = Saves_GetSlot(slot);
    if (!replay->valid) {
        Ascii_AddFormat(pos, g_Strings[STRING_MENU_REPLAY_EMPTY], slot + 1);
        return;
    }
    const REPLAY_SUMMARY *const summary = &replay->summary;
    const time_t date = summary->date;
    const struct tm *const local = localtime(&date);
    Ascii_AddFormat(
        pos, g_Strings[STRING_MENU_REPLAY], slot + 1, summary->name,
        local->tm_year % 100, local->tm_mon + 1, local->tm_mday, local->tm_hour,
        local->tm_min, M_ShotName(summary), M_DifficultyName(summary),
        M_StageName(summary), (double)summary->slowdown);
}

static uint32_t M_RowColor(const int32_t row)
{
    return row == g_Menu->cursor.selection ? M_COLOR_SELECTED : M_COLOR_ROW;
}

static void M_DrawSlots(void)
{
    VEC3 pos = { M_ROW_X, M_ROW_Y, 0.0f };
    for (int32_t slot = 0; slot < SAVED_REPLAY_SLOT_COUNT; slot++) {
        Ascii_SetColor(M_RowColor(slot));
        M_AddReplayRow(pos, slot);
        pos.y += M_ROW_HEIGHT;
    }
}

// Queues the picked replay's row, which slides from its place in the
// list to the top, then the score at the end of each stage it holds.
static void M_DrawStages(void)
{
    const int32_t picked = m_Replays.picked;
    VEC3 pos = { M_PICKED_X, M_PICKED_Y, 0.0f };
    if (g_Menu->timer.current < M_PICKED_SLIDE_CALCS) {
        const float left = (float)M_PICKED_SLIDE_CALCS - g_Menu->timer.elapsed;
        pos.y += left * ((float)picked * M_ROW_HEIGHT) * 0.1f;
    }
    M_AddReplayRow(pos, picked);
    if (g_Menu->timer.current < M_PICKED_SLIDE_CALCS) {
        return;
    }
    const REPLAY_SUMMARY *const summary = &Saves_GetSlot(picked)->summary;
    pos = (VEC3) { M_STAGE_X, M_STAGE_Y, 0.0f };
    for (int32_t row = 0; row < M_STAGE_ROWS; row++) {
        const int32_t stage = row + 1;
        const char *const label = g_Strings[m_StageLabels[row]];
        Ascii_SetColor(M_RowColor(row));
        if (summary->stages[stage]) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_RESULT_PRACTICE], label,
                summary->stage_scores[stage], summary->stage_continues[stage]);
        } else {
            Ascii_AddFormat(pos, g_Strings[STRING_PRACTICE_SCORE_EMPTY], label);
        }
        pos.y += M_STAGE_HEIGHT;
    }
}

// Queues the rows of the slots while the cursor moves over them, and the
// stages of the picked replay while the cursor moves over those, the row
// at the cursor in yellow.
static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAYS
        || (g_Menu->phase != M_PHASE_SLOTS
            && g_Menu->phase != M_PHASE_STAGES)) {
        return;
    }
    Ascii_SetShadow(true);
    if (g_Menu->phase == M_PHASE_SLOTS) {
        M_DrawSlots();
    } else {
        M_DrawStages();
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
        Anm_Interrupt(m_Replays.ascii_frame, 1);
        m_Replays.ascii_frame = 0;
    }
}

const SCENE_STRATEGY g_SceneReplays = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
