#include "th08/scenes/select.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/menu.h"
#include "th08/progress.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
// A menu takes input from this calc of its state on.
#define M_INPUT_FROM 8
#define M_TEAM_COUNT 4
#define M_PRACTICE_STAGE_COUNT 8

// Numbers the select's sprites, after the title menu's.
typedef enum {
    M_SPRITE_CHARACTERS = 0x6f, // to 0x82, see m_CharacterSprites
    M_SPRITE_CHARACTERS_END = 0x83,
    M_SPRITE_DIFFICULTIES = 0x83, // Easy to Lunatic, then Extra
    M_SPRITE_EXTRA = 0x87,
    M_SPRITE_PRACTICE_SCORES = 0x8d, // 96 below the header
} M_SPRITE;

// Numbers title01.anm's sprites of the clears that the character select
// shows for the team at the cursor.
typedef enum {
    M_CLEAR_MARK_FINAL_A = 0x91,
    M_CLEAR_MARK_BOTH = 0x92,
    M_CLEAR_MARK_FINAL_B = 0x93,
    M_CLEAR_MARK_FINAL_B_HERE = 0x94,
} M_CLEAR_MARK;

typedef enum {
    M_STATE_DIFFICULTY,
    M_STATE_CHARACTER,
    M_STATE_PRACTICE_DIFFICULTY,
    M_STATE_PRACTICE_CHARACTER,
    M_STATE_PRACTICE_STAGE,
    M_STATE_EXTRA_DIFFICULTY,
    M_STATE_EXTRA_CHARACTER,
} M_STATE;

// Names the steps of the states. Each state starts at M_SUB_BEGIN.
typedef enum {
    M_SUB_BEGIN,
    M_SUB_UPDATE,
    M_SUB_END, // the difficulty menu only
} M_SUB_STATE;

typedef struct {
    M_STATE state;
    M_STATE prev_state;
    M_SUB_STATE sub_state;
    int32_t cursor;
    int32_t state_frames;
    int32_t input_lockout;
    // Walks back to the practice stage select, as after a practice.
    bool returning;
    // Shows the clears of the team at the cursor.
    ANM_VM clear_mark;
} M_SELECT;

// Runs one menu of the select, the same for its normal, practice and Extra
// states, one hook per sub-state.
typedef struct {
    // Shows the menu on its first frame, at M_SUB_BEGIN.
    CHAIN_STATUS (*begin)(M_SELECT *select);
    // Moves the cursor and takes the choice each frame, at M_SUB_UPDATE.
    CHAIN_STATUS (*update)(M_SELECT *select);
    // Waits out the way back to the title at M_SUB_END, which only the
    // difficulty menu reaches; without it the frames are only counted.
    CHAIN_STATUS (*end)(M_SELECT *select);
} M_MENU_STRATEGY;

// By shot, the sprites that show it: the portrait, the two characters,
// and the one in front, or -1 for none. A team shows both characters; a
// character alone shows itself in front of its partner.
static const int32_t m_CharacterSprites[SHOT_TYPE_COUNT][4] = {
    { 0x77, 0x6f, 0x70, -1 }, { 0x78, 0x72, 0x71, -1 },
    { 0x79, 0x73, 0x74, -1 }, { 0x7a, 0x76, 0x75, -1 },
    { 0x7b, 0x6f, -1, 0x70 }, { 0x7c, 0x70, -1, 0x6f },
    { 0x7d, 0x72, -1, 0x71 }, { 0x7e, 0x71, -1, 0x72 },
    { 0x7f, 0x73, -1, 0x74 }, { 0x80, 0x74, -1, 0x73 },
    { 0x81, 0x76, -1, 0x75 }, { 0x82, 0x75, -1, 0x76 },
};

static const char *const m_StageNames[M_PRACTICE_STAGE_COUNT] = {
    "Stage1 ", "Stage2 ", "Stage3 ", "Stage4A",
    "Stage4B", "Stage5 ", "Stage6A", "Stage6B",
};

static M_SELECT m_Select;

static void M_SetState(M_SELECT *const select, const M_STATE state)
{
    select->prev_state = select->state;
    select->state = state;
    select->state_frames = 0;
    select->input_lockout = 0;
    select->sub_state = M_SUB_BEGIN;
}

static CHAIN_STATUS M_Count(M_SELECT *const select)
{
    select->state_frames++;
    select->input_lockout++;
    return CHAIN_CONTINUE;
}

// Steps the menu before the select runs again in this calc, as the
// original's title calc does.
static CHAIN_STATUS M_Again(void)
{
    Menu_Step();
    return CHAIN_AGAIN;
}

// Pops itself and the title after a file failed to load, which quits. The
// original removes the title and leaves the game in no scene.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_CONTINUE;
}

// Starts the game that the session holds. Gameplay is not ported yet: the
// start switches to a scene that fails to begin, and the game quits.
static CHAIN_STATUS M_StartPlay(void)
{
    Session_SetReplay(false);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Sound_StopMusic();
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static bool M_IsExtraState(const M_STATE state)
{
    return state == M_STATE_EXTRA_DIFFICULTY
        || state == M_STATE_EXTRA_CHARACTER;
}

static M_STATE M_SelectState(const M_STATE normal, const M_STATE practice)
{
    return g_Session->run.in_practice ? practice : normal;
}

// Returns the shots that the character select offers: the teams, and the
// characters alone once every team opens the Extra stage.
static int32_t M_ShotCount(void)
{
    return Progress_AllShotsHaveExtraOpen() ? SHOT_TYPE_COUNT : M_TEAM_COUNT;
}

// Moves the cursor by step through count entries until it reaches an open
// one, as the original's loops do. The count stops a hang.
static void M_SkipLocked(
    M_SELECT *const select, const int32_t count, const int32_t step,
    bool (*const open)(int32_t))
{
    for (int32_t i = 0; i < count && !open(select->cursor); i++) {
        select->cursor += step;
        if (select->cursor >= count) {
            select->cursor -= count;
        }
        if (select->cursor < 0) {
            select->cursor += count;
        }
    }
}

// Sends 8 to the character sprites, 9 to those of shot from column first
// on and 0x17 to the one in front. Shows those, and the others only with
// show_all.
static void M_ShowShot(
    const int32_t shot, const int32_t first, const bool show_all)
{
    const int32_t *const sprites = m_CharacterSprites[shot];
    for (int32_t i = M_SPRITE_CHARACTERS; i < M_SPRITE_CHARACTERS_END; i++) {
        ANM_VM *const vm = Menu_GetSprite(i);
        vm->visible = show_all;
        vm->pending_interrupt = 8;
        for (int32_t column = first; column < 3; column++) {
            if (sprites[column] == i) {
                vm->visible = true;
                vm->pending_interrupt = 9;
            }
        }
        if (sprites[3] == i) {
            vm->visible = true;
            vm->pending_interrupt = 0x17;
        }
    }
}

static void M_HighlightDifficulty(const M_SELECT *const select)
{
    Menu_ShowChoice(M_SPRITE_DIFFICULTIES, 4, select->cursor);
    for (int32_t i = 0; i < 4; i++) {
        Menu_GetSprite(M_SPRITE_DIFFICULTIES + i)->pending_interrupt = 0x19;
    }
    Menu_GetSprite(M_SPRITE_DIFFICULTIES + select->cursor)->pending_interrupt =
        0x18;
}

static CHAIN_STATUS M_DifficultyBegin(M_SELECT *const select)
{
    const bool extra = M_IsExtraState(select->state);
    if (select->input_lockout == 0) {
        const M_STATE prev = select->prev_state;
        if (prev != M_STATE_CHARACTER && prev != M_STATE_PRACTICE_CHARACTER
            && prev != M_STATE_EXTRA_CHARACTER) {
            const RESULT result = Anm_LoadSurface(0, "title/select00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
        }
        // th08 has no Phantasm: the Extra difficulty is the one choice.
        if (!extra) {
            Menu_Interrupt(7);
            select->cursor = g_Settings->difficulty;
            if (select->cursor >= 4) {
                select->cursor = 1;
            }
            M_HighlightDifficulty(select);
        } else {
            Menu_Interrupt(12);
            select->cursor = 0;
            Menu_SetSprite(Menu_GetSprite(M_SPRITE_EXTRA), 0);
        }
        select->state_frames = 0;
        Menu_HideHelp();
    }
    if (select->returning) {
        M_SetState(select, M_STATE_PRACTICE_CHARACTER);
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    if (select->input_lockout == M_INPUT_FROM) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_DifficultyUpdate(M_SELECT *const select)
{
    const bool extra = M_IsExtraState(select->state);
    if (Menu_MoveCursor(&select->cursor, extra ? 1 : 4) != 0 && !extra) {
        M_HighlightDifficulty(select);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Settings_SetDifficulty(extra ? select->cursor + 4 : select->cursor);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        const M_STATE normal =
            M_SelectState(M_STATE_CHARACTER, M_STATE_PRACTICE_CHARACTER);
        M_SetState(select, extra ? M_STATE_EXTRA_CHARACTER : normal);
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Settings_SetDifficulty(extra ? select->cursor + 4 : select->cursor);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->sub_state = M_SUB_END;
        select->state_frames = 0;
        Menu_Interrupt(6);
    }
    return M_Count(select);
}

// Goes back to the title's Start, Extra Start or Practice Start.
static CHAIN_STATUS M_DifficultyEnd(M_SELECT *const select)
{
    const bool extra = M_IsExtraState(select->state);
    if (select->state_frames >= 20) {
        int32_t cursor = 1;
        if (!extra) {
            cursor = g_Session->run.in_practice ? 3 : 0;
        }
        Menu_SetReturn(MENU_RETURN_MENU, cursor);
        Session_SetPractice(false);
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_CharacterBegin(M_SELECT *const select)
{
    if (select->input_lockout == 0) {
        select->cursor = g_Session->run.character;
        Menu_Interrupt(8);
        const int32_t difficulty = g_Settings->difficulty;
        Menu_GetSprite(M_SPRITE_DIFFICULTIES + difficulty)->pending_interrupt =
            9;
        if (select->state == M_STATE_EXTRA_CHARACTER) {
            M_SkipLocked(select, M_ShotCount(), 1, Progress_HasExtraOpen);
        }
        M_ShowShot(select->cursor, 0, false);
        select->state_frames = 0;
    }
    if (select->returning) {
        M_SetState(select, M_STATE_PRACTICE_STAGE);
        select->cursor = g_Session->run.stage;
        return CHAIN_CONTINUE;
    }
    if (select->input_lockout == M_INPUT_FROM) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_CharacterUpdate(M_SELECT *const select)
{
    const int32_t count = M_ShotCount();
    if (select->cursor >= count) {
        select->cursor = 0;
    }
    const int32_t step = Menu_MoveCursorLR(&select->cursor, count);
    if (step != 0) {
        if (select->state == M_STATE_EXTRA_CHARACTER) {
            M_SkipLocked(select, count, step, Progress_HasExtraOpen);
        }
        M_ShowShot(select->cursor, 0, true);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Session_SetCharacter((uint8_t)select->cursor);
        Session_SetShotType(0);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        if (select->state == M_STATE_PRACTICE_CHARACTER) {
            select->cursor = g_Session->run.stage;
            M_SetState(select, M_STATE_PRACTICE_STAGE);
            return M_Again();
        }
        Session_SetDifficulty(g_Settings->difficulty);
        const bool extra = select->state == M_STATE_EXTRA_CHARACTER;
        Session_SetStage(extra ? g_Session->run.difficulty + 4 : 0);
        return M_StartPlay();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Session_SetCharacter((uint8_t)select->cursor);
        const M_STATE normal =
            M_SelectState(M_STATE_DIFFICULTY, M_STATE_PRACTICE_DIFFICULTY);
        const bool extra = select->state == M_STATE_EXTRA_CHARACTER;
        M_SetState(select, extra ? M_STATE_EXTRA_DIFFICULTY : normal);
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    return M_Count(select);
}

static bool M_HasCleared(
    const uint16_t *const cleared, const int32_t stage,
    const int32_t difficulty)
{
    return (cleared[difficulty] & 1 << stage) != 0;
}

// Returns whether the shot cleared stage on Easy, Normal, Hard or Lunatic.
static bool M_HasClearedMain(const uint16_t *const cleared, const int32_t stage)
{
    for (int32_t difficulty = 0; difficulty < DIFFICULTY_EXTRA; difficulty++) {
        if (M_HasCleared(cleared, stage, difficulty)) {
            return true;
        }
    }
    return false;
}

// Returns the clear mark of the shot at the cursor on the select's
// difficulty, or -1 for none.
static int32_t M_ClearMark(const M_SELECT *const select)
{
    const CLEARS *const clears = &g_Progress->clears[select->cursor];
    const int32_t difficulty = g_Settings->difficulty;
    const bool final_b_here =
        M_HasCleared(clears->no_continues, STAGE_6B, difficulty);
    if (final_b_here
        && M_HasCleared(clears->with_continues, STAGE_6A, difficulty)) {
        return M_CLEAR_MARK_BOTH;
    }
    if (final_b_here) {
        return M_CLEAR_MARK_FINAL_B_HERE;
    }
    if (M_HasClearedMain(clears->no_continues, STAGE_6B)
        || select->cursor >= M_TEAM_COUNT) {
        return M_CLEAR_MARK_FINAL_B;
    }
    if (M_HasClearedMain(clears->with_continues, STAGE_6A)) {
        return M_CLEAR_MARK_FINAL_A;
    }
    return -1;
}

// Draws the clear mark of the shot at the cursor, as the original's
// DrawCharacterMenu does once the character select takes input.
static void M_DrawClearMark(M_SELECT *const select)
{
    if (select->input_lockout <= M_INPUT_FROM) {
        return;
    }
    const int32_t mark = M_ClearMark(select);
    if (mark < 0) {
        return;
    }
    ANM_VM *const vm = &select->clear_mark;
    Anm_ClearVm(vm);
    Anm_ResetVm(vm);
    Anm_SetSprite(vm, MENU_FIRST_SPRITE + mark);
    vm->anchor = 3;
    vm->pos = (VEC3) { 400.0f, 170.0f, 0.0f };
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    draw.part = MENU_SPRITE_COUNT + 1;
    Anm_DrawUnrotated(vm, &draw);
}

// Returns the stages that the practice offers as bits: the stages the
// shot reached on the difficulty, the first stage at least, and both
// stage 4s once Final B is cleared.
static uint16_t M_PracticeStages(void)
{
    const CLEARS *const clears = &g_Progress->clears[g_Session->run.character];
    uint16_t stages = clears->with_continues[g_Settings->difficulty];
    if (stages == 0) {
        stages = 1;
    }
    if ((stages & 1 << STAGE_6B) != 0) {
        stages |= 1 << STAGE_4A | 1 << STAGE_4B;
    }
    return stages;
}

static bool M_IsPracticeStageOpen(const int32_t stage)
{
    return (M_PracticeStages() & 1 << stage) != 0;
}

static CHAIN_STATUS M_PracticeStageBegin(M_SELECT *const select)
{
    if (select->input_lockout == 0) {
        Menu_Interrupt(0x12);
        select->returning = false;
        M_ShowShot(g_Session->run.character, 1, false);
        select->state_frames = 0;
        Session_SetPractice(true);
    }
    if (select->input_lockout == M_INPUT_FROM) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_PracticeStageUpdate(M_SELECT *const select)
{
    if (!M_IsPracticeStageOpen(select->cursor)) {
        select->cursor = 0;
    }
    const int32_t step =
        Menu_MoveCursor(&select->cursor, M_PRACTICE_STAGE_COUNT);
    if (step != 0) {
        M_SkipLocked(
            select, M_PRACTICE_STAGE_COUNT, step, M_IsPracticeStageOpen);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        Session_SetDifficulty(g_Settings->difficulty);
        Session_SetStage(select->cursor);
        return M_StartPlay();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->cursor = g_Session->run.character;
        M_SetState(select, M_STATE_PRACTICE_CHARACTER);
        return M_Again();
    }
    return M_Count(select);
}

// Draws the practice score and the plays of each stage beside the
// practice stage select: the open stages grey, the others dark.
static void M_DrawPracticeScores(const M_SELECT *const select)
{
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
    VEC3 pos = Menu_GetSprite(M_SPRITE_PRACTICE_SCORES)->pos;
    pos.y -= 96.0f;
    Ascii_AddString(pos, g_Strings[STRING_PRACTICE_STAGE_HEADER]);
    pos.y += 16.0f;
    const int32_t shot = g_Session->run.character;
    const int32_t difficulty = g_Settings->difficulty;
    const PRACTICE_SCORES *const scores = &g_Progress->practice[shot];
    for (int32_t i = 0; i < M_PRACTICE_STAGE_COUNT; i++) {
        Ascii_SetHighlight(i == select->cursor);
        if (i == select->cursor) {
            Ascii_SetColor(COLOR_WHITE);
        } else if (M_IsPracticeStageOpen(i)) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xa0, 0xa0, 0xa0));
        } else {
            Ascii_SetColor(COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
        }
        Ascii_AddFormat(
            pos, g_Strings[STRING_PRACTICE_SCORE], m_StageNames[i],
            (int32_t)scores->scores[i][difficulty],
            (int32_t)scores->play_count[i][difficulty]);
        pos.y += 16.0f;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
}

static const M_MENU_STRATEGY m_Difficulty = {
    .begin = M_DifficultyBegin,
    .update = M_DifficultyUpdate,
    .end = M_DifficultyEnd,
};

static const M_MENU_STRATEGY m_Character = {
    .begin = M_CharacterBegin,
    .update = M_CharacterUpdate,
};

static const M_MENU_STRATEGY m_PracticeStage = {
    .begin = M_PracticeStageBegin,
    .update = M_PracticeStageUpdate,
};

static const M_MENU_STRATEGY *const m_Menus[] = {
    [M_STATE_DIFFICULTY] = &m_Difficulty,
    [M_STATE_CHARACTER] = &m_Character,
    [M_STATE_PRACTICE_DIFFICULTY] = &m_Difficulty,
    [M_STATE_PRACTICE_CHARACTER] = &m_Character,
    [M_STATE_PRACTICE_STAGE] = &m_PracticeStage,
    [M_STATE_EXTRA_DIFFICULTY] = &m_Difficulty,
    [M_STATE_EXTRA_CHARACTER] = &m_Character,
};

static CHAIN_STATUS M_Update(void)
{
    M_SELECT *const select = &m_Select;
    const M_MENU_STRATEGY *const menu = m_Menus[select->state];
    switch (select->sub_state) {
    case M_SUB_BEGIN:
        return menu->begin(select);
    case M_SUB_UPDATE:
        return menu->update(select);
    case M_SUB_END:
        if (menu->end != nullptr) {
            return menu->end(select);
        }
        break;
    }
    return M_Count(select);
}

static void M_Draw(void)
{
    if (m_Select.state == M_STATE_CHARACTER) {
        M_DrawClearMark(&m_Select);
    } else if (m_Select.state == M_STATE_PRACTICE_STAGE) {
        M_DrawPracticeScores(&m_Select);
    }
}

// Opens the difficulty select of the title menu's entry: start, Extra
// start or practice start, or the practice's after a practice.
static RESULT M_Begin(const SCENE from)
{
    memset(&m_Select, 0, sizeof(m_Select));
    m_Select.returning = g_Menu->from_practice;
    if (m_Select.returning) {
        M_SetState(&m_Select, M_STATE_PRACTICE_DIFFICULTY);
        return OK;
    }
    switch (g_Menu->cursor) {
    case 1:
        M_SetState(&m_Select, M_STATE_EXTRA_DIFFICULTY);
        break;
    case 3:
        M_SetState(&m_Select, M_STATE_PRACTICE_DIFFICULTY);
        break;
    default:
        M_SetState(&m_Select, M_STATE_DIFFICULTY);
        break;
    }
    return OK;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
