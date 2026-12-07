#include "th07/scenes/select.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/menu.h"
#include "th07/progress.h"
#include "th07/scene.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0

typedef enum {
    M_STATE_DIFFICULTY,
    M_STATE_CHARACTER,
    M_STATE_SHOT,
    M_STATE_PRACTICE_DIFFICULTY,
    M_STATE_PRACTICE_CHARACTER,
    M_STATE_PRACTICE_SHOT,
    M_STATE_PRACTICE_STAGE,
    M_STATE_EXTRA_DIFFICULTY,
    M_STATE_EXTRA_CHARACTER,
    M_STATE_EXTRA_SHOT,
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

static const STRING m_PracticeStageNames[6] = {
    STRING_PRACTICE_STAGE_1, STRING_PRACTICE_STAGE_2, STRING_PRACTICE_STAGE_3,
    STRING_PRACTICE_STAGE_4, STRING_PRACTICE_STAGE_5, STRING_PRACTICE_STAGE_6,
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

static int32_t M_MoveCursorSideways(M_SELECT *const select, const int32_t count)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        select->cursor--;
        if (select->cursor < 0) {
            select->cursor += count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        return -1;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        select->cursor++;
        if (select->cursor >= count) {
            select->cursor -= count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        return 1;
    }
    return 0;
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

static CHAIN_STATUS M_StartPlay(void)
{
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Sound_StopMusic();
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static bool M_IsExtraState(const M_STATE state)
{
    return state == M_STATE_EXTRA_DIFFICULTY || state == M_STATE_EXTRA_CHARACTER
        || state == M_STATE_EXTRA_SHOT;
}

static bool M_CharacterOpen(const int32_t character)
{
    switch (g_Settings->difficulty) {
    case DIFFICULTY_EXTRA:
        return Progress_IsExtraUnlocked(character * 2)
            || Progress_IsExtraUnlocked(character * 2 + 1);
    case DIFFICULTY_PHANTASM:
        return Progress_IsPhantasmUnlocked(character * 2)
            || Progress_IsPhantasmUnlocked(character * 2 + 1);
    default:
        return true;
    }
}

static bool M_ShotOpen(const int32_t shot)
{
    const int32_t index = g_Session->run.character * 2 + shot;
    switch (g_Settings->difficulty) {
    case DIFFICULTY_EXTRA:
        return Progress_IsExtraUnlocked(index);
    case DIFFICULTY_PHANTASM:
        return Progress_IsPhantasmUnlocked(index);
    default:
        return true;
    }
}

// Moves the cursor on to the next open entry, as the original's loops do.
// The selects open only with one entry open; the count stops a hang anyway.
static void M_SkipLocked(
    M_SELECT *const select, const int32_t count, bool (*const open)(int32_t))
{
    for (int32_t i = 0; i < count && !open(select->cursor); i++) {
        select->cursor++;
        if (select->cursor >= count) {
            select->cursor -= count;
        }
    }
}

// Shows or hides the five sprites of a character: its two shot types, its
// portrait and two more.
static void M_ShowCharacter(
    M_SELECT *const select, const int32_t character, const bool visible)
{
    if (character >= CHARACTER_COUNT) {
        return;
    }
    const int32_t indices[] = {
        0x48 + character * 3, 0x49 + character * 3, 0x47 + character * 3,
        0x50 + character,     0x53 + character,
    };
    for (size_t i = 0; i < ARRAY_SIZE(indices); i++) {
        Menu_GetSprite(indices[i])->visible = visible;
    }
}

static void M_ShowCharacters(M_SELECT *const select, const bool visible)
{
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        M_ShowCharacter(select, character, visible);
    }
}

// Sends 9 to the chosen character's sprites and 8 to the others'. clear
// also makes the others transparent.
static void M_ChooseCharacter(M_SELECT *const select, const bool clear)
{
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        const int32_t indices[] = {
            0x47 + character * 3,
            0x50 + character,
            0x53 + character,
        };
        for (size_t i = 0; i < ARRAY_SIZE(indices); i++) {
            ANM_VM *const vm = Menu_GetSprite(indices[i]);
            vm->pending_interrupt = character == select->cursor ? 9 : 8;
            if (clear && character != select->cursor) {
                vm->color &= 0xffffff;
            }
        }
    }
}

static void M_MarkDifficulty(M_SELECT *const select)
{
    const int32_t difficulty = g_Settings->difficulty;
    if (difficulty < DIFFICULTY_EXTRA) {
        Menu_GetSprite(difficulty + 0x43)->pending_interrupt = 9;
    } else if (!Progress_IsAnyPhantasmUnlocked()) {
        Menu_GetSprite(0xa1)->pending_interrupt = 9;
    } else {
        Menu_GetSprite(difficulty + 0x9e)->pending_interrupt = 9;
    }
}

static M_STATE M_SelectState(const M_STATE normal, const M_STATE practice)
{
    return g_Session->run.in_practice ? practice : normal;
}

static void M_HighlightDifficulty(M_SELECT *const select)
{
    if (!M_IsExtraState(select->state)) {
        Menu_ShowChoice(0x43, 4, select->cursor);
    } else {
        Menu_ShowChoice(0xa2, 2, select->cursor);
    }
}

static CHAIN_STATUS M_DifficultyBegin(M_SELECT *const select)
{
    const bool extra = M_IsExtraState(select->state);
    if (select->input_lockout == 0) {
        const M_STATE prev = select->prev_state;
        if (prev != M_STATE_CHARACTER && prev != M_STATE_PRACTICE_CHARACTER
            && prev != M_STATE_EXTRA_CHARACTER) {
            const RESULT result = Anm_LoadSurface(0, "data/title/select00.jpg");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
        }
        select->cursor = g_Settings->difficulty;
        if (!extra) {
            Menu_Interrupt(7);
        } else if (!Progress_IsAnyPhantasmUnlocked()) {
            Menu_Interrupt(12);
            select->cursor = 4;
        } else {
            Menu_Interrupt(22);
        }
        if (!extra) {
            if (select->cursor >= 4) {
                select->cursor = 1;
            }
        } else {
            select->cursor -= 4;
            if (select->cursor < 0) {
                select->cursor = 0;
            }
        }
        M_HighlightDifficulty(select);
        select->state_frames = 0;
        Menu_HideHelp();
    }
    if (select->returning) {
        M_SetState(select, M_STATE_PRACTICE_CHARACTER);
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    if (select->input_lockout == 30) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_DifficultyUpdate(M_SELECT *const select)
{
    const bool extra = M_IsExtraState(select->state);
    const int32_t count =
        !extra ? 4 : (Progress_IsAnyPhantasmUnlocked() ? 2 : 1);
    if (Menu_MoveCursor(&select->cursor, count) != 0
        && (!extra || count == 2)) {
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

static CHAIN_STATUS M_DifficultyEnd(M_SELECT *const select)
{
    const bool extra = M_IsExtraState(select->state);
    if (select->state_frames >= 30) {
        int32_t cursor = 1;
        if (!extra) {
            cursor = g_Session->run.in_practice ? 2 : 0;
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
        Menu_Interrupt(8);
        M_MarkDifficulty(select);
        select->cursor = g_Session->run.character;
        M_SkipLocked(select, 3, M_CharacterOpen);
        M_ShowCharacters(select, false);
        M_ShowCharacter(select, select->cursor, true);
        M_ChooseCharacter(select, true);
        select->state_frames = 0;
    }
    if (select->returning) {
        M_SetState(select, M_STATE_PRACTICE_SHOT);
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    if (select->input_lockout == 30) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_CharacterUpdate(M_SELECT *const select)
{
    if (M_MoveCursorSideways(select, 3) != 0) {
        M_SkipLocked(select, 3, M_CharacterOpen);
        M_ShowCharacters(select, true);
        M_ChooseCharacter(select, false);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Session_SetCharacter((uint8_t)select->cursor);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_SetState(
            select,
            select->state == M_STATE_EXTRA_CHARACTER
                ? M_STATE_EXTRA_SHOT
                : M_SelectState(M_STATE_SHOT, M_STATE_PRACTICE_SHOT));
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Session_SetCharacter((uint8_t)select->cursor);
        M_SetState(
            select,
            select->state == M_STATE_EXTRA_CHARACTER
                ? M_STATE_EXTRA_DIFFICULTY
                : M_SelectState(
                      M_STATE_DIFFICULTY, M_STATE_PRACTICE_DIFFICULTY));
        select->cursor = 0;
        return CHAIN_CONTINUE;
    }
    return M_Count(select);
}

// Shows the chosen character's portrait and shot types.
static void M_ShowShots(M_SELECT *const select)
{
    const int32_t character = g_Session->run.character;
    if (character < CHARACTER_COUNT) {
        M_ShowCharacter(select, character, true);
        Menu_GetSprite(0x50 + character)->visible = false;
        Menu_GetSprite(0x53 + character)->visible = false;
    }
}

static void M_HighlightShot(M_SELECT *const select)
{
    const int32_t first = 0x48 + g_Session->run.character * 3;
    Menu_SetSprite(Menu_GetSprite(first + 1 - select->cursor), 1);
    Menu_SetSprite(Menu_GetSprite(first + select->cursor), 0);
}

static CHAIN_STATUS M_ShotBegin(M_SELECT *const select)
{
    if (select->input_lockout == 0) {
        Menu_Interrupt(10);
        M_MarkDifficulty(select);
        M_ShowCharacters(select, false);
        select->cursor = g_Session->run.shot_type;
        M_SkipLocked(select, 2, M_ShotOpen);
        M_ShowShots(select);
        if (g_Session->run.character < CHARACTER_COUNT) {
            M_HighlightShot(select);
        }
        select->state_frames = 0;
    }
    if (select->returning) {
        M_SetState(select, M_STATE_PRACTICE_STAGE);
        select->returning = false;
        select->cursor = g_Session->run.stage - 1;
        return CHAIN_CONTINUE;
    }
    if (select->input_lockout == 30) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_ShotUpdate(M_SELECT *const select)
{
    if (Menu_MoveCursor(&select->cursor, 2) != 0) {
        M_SkipLocked(select, 2, M_ShotOpen);
        if (g_Session->run.character < CHARACTER_COUNT) {
            M_HighlightShot(select);
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Session_SetShotType((uint8_t)select->cursor);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        if (!g_Session->run.in_practice) {
            Session_SetDifficulty(g_Settings->difficulty);
            Session_SetStage(
                g_Session->run.difficulty < DIFFICULTY_EXTRA
                    ? 0
                    : g_Session->run.difficulty + 2);
            return M_StartPlay();
        }
        select->cursor = 0;
        M_SetState(select, M_STATE_PRACTICE_STAGE);
        return M_Again();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Session_SetShotType((uint8_t)select->cursor);
        M_SetState(
            select,
            select->state == M_STATE_EXTRA_SHOT
                ? M_STATE_EXTRA_CHARACTER
                : M_SelectState(M_STATE_CHARACTER, M_STATE_PRACTICE_CHARACTER));
        M_ShowCharacters(select, true);
        return M_Again();
    }
    return M_Count(select);
}

static int32_t M_PracticeStages(void)
{
    const int32_t shot =
        g_Session->run.character * 2 + g_Session->run.shot_type;
    int32_t count =
        g_Progress->clears[shot].with_continues[g_Settings->difficulty];
    if (count >= 99) {
        count = 6;
    }
    return count;
}

static CHAIN_STATUS M_PracticeStageBegin(M_SELECT *const select)
{
    if (select->input_lockout == 0) {
        Menu_Interrupt(18);
        M_ShowCharacters(select, false);
        M_ShowShots(select);
        select->state_frames = 0;
        Session_SetPractice(true);
    }
    if (select->input_lockout == 30) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_PracticeStageUpdate(M_SELECT *const select)
{
    const int32_t count = M_PracticeStages();
    if (select->cursor >= count) {
        select->cursor = 0;
    }
    Menu_MoveCursor(&select->cursor, count);
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        Session_SetDifficulty(g_Settings->difficulty);
        Session_SetStage(select->cursor);
        return M_StartPlay();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->cursor = g_Session->run.shot_type;
        // The original goes back to the shot select of a normal start,
        // which still starts a practice.
        M_SetState(select, M_STATE_SHOT);
        M_ShowCharacters(select, true);
        return M_Again();
    }
    return M_Count(select);
}

static void M_DrawPracticeScores(const M_SELECT *const select)
{
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
    VEC3 pos = Menu_GetSprite(0x83)->pos;
    Ascii_AddString(pos, g_Strings[STRING_PRACTICE_STAGE_HEADER]);
    pos.y += 16.0f;
    const int32_t shot =
        g_Session->run.character * 2 + g_Session->run.shot_type;
    const int32_t difficulty = g_Settings->difficulty;
    const int32_t cleared = g_Progress->clears[shot].with_continues[difficulty];
    for (int32_t i = 0; i < 6; i++) {
        Ascii_SetHighlight(i == select->cursor);
        if (i == select->cursor) {
            Ascii_SetColor(COLOR_WHITE);
        } else if (i < cleared) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xa0, 0xa0, 0xa0));
        } else {
            Ascii_SetColor(COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
        }
        Ascii_AddFormat(
            pos, g_Strings[STRING_PRACTICE_SCORE],
            g_Strings[m_PracticeStageNames[i]],
            (int32_t)g_Progress->practice[shot][i][difficulty].score,
            (int32_t)g_Progress->practice[shot][i][difficulty].play_count);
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

static const M_MENU_STRATEGY m_Shot = {
    .begin = M_ShotBegin,
    .update = M_ShotUpdate,
};

static const M_MENU_STRATEGY m_PracticeStage = {
    .begin = M_PracticeStageBegin,
    .update = M_PracticeStageUpdate,
};

static const M_MENU_STRATEGY *const m_Menus[] = {
    [M_STATE_DIFFICULTY] = &m_Difficulty,
    [M_STATE_CHARACTER] = &m_Character,
    [M_STATE_SHOT] = &m_Shot,
    [M_STATE_PRACTICE_DIFFICULTY] = &m_Difficulty,
    [M_STATE_PRACTICE_CHARACTER] = &m_Character,
    [M_STATE_PRACTICE_SHOT] = &m_Shot,
    [M_STATE_PRACTICE_STAGE] = &m_PracticeStage,
    [M_STATE_EXTRA_DIFFICULTY] = &m_Difficulty,
    [M_STATE_EXTRA_CHARACTER] = &m_Character,
    [M_STATE_EXTRA_SHOT] = &m_Shot,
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
    if (m_Select.state == M_STATE_PRACTICE_STAGE) {
        M_DrawPracticeScores(&m_Select);
    }
}

// Opens the difficulty select of the title menu's entry: start, Extra
// start or practice start.
static RESULT M_Begin(const SCENE from)
{
    memset(&m_Select, 0, sizeof(m_Select));
    m_Select.returning = g_Menu->from_practice;
    switch (g_Menu->cursor) {
    case 1:
        M_SetState(&m_Select, M_STATE_EXTRA_DIFFICULTY);
        break;
    case 2:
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
