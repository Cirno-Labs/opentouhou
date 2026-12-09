#include "th06/scenes/select.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/menu.h"
#include "th06/progress.h"
#include "th06/session.h"
#include "th06/settings.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/color.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 0

typedef enum {
    M_STATE_DIFFICULTY,
    M_STATE_CHARACTER,
    M_STATE_SHOT,
    M_STATE_PRACTICE_STAGE,
} M_STATE;

typedef struct {
    M_STATE state;
    int32_t cursor;
    int32_t frames;
} M_SELECT;

// Runs one menu of the select. Unlike th07's, it has no begin or end hook:
// the original opens each menu from the one it leaves.
typedef struct {
    // Moves the cursor and takes the choice each frame.
    CHAIN_STATUS (*update)(M_SELECT *select);
} M_MENU_STRATEGY;

static M_SELECT m_Select;

static int32_t M_Shot(void)
{
    return g_Session->run.character * 2 + g_Session->run.shot_type;
}

// Returns the number of practice stages: the stages cleared, at most six,
// and five on Easy, which ends at the fifth.
static int32_t M_PracticeStages(void)
{
    const int32_t cleared =
        g_Progress->clears[M_Shot()].with_continues[g_Session->run.difficulty];
    int32_t stages = cleared > 6 ? 6 : cleared;
    if (g_Session->run.difficulty == DIFFICULTY_EASY && stages == 6) {
        stages = 5;
    }
    return stages;
}

static RESULT M_LoadSelectResources(void)
{
    for (int32_t i = 0x15; i <= 0x1a; i++) {
        Anm_Free(i);
    }
    MUST(Anm_LoadSurface(0, "data/title/select00.jpg"));
    MUST(Anm_Load(0x1b, "data/select01.anm", 0x150));
    MUST(Anm_Load(0x1c, "data/select02.anm", 0x153));
    MUST(Anm_Load(0x1d, "data/select03.anm", 0x15a));
    MUST(Anm_Load(0x1e, "data/select04.anm", 0x15c));
    MUST(Anm_Load(0x1f, "data/select05.anm", 0x155));
    MUST(Anm_Load(0x20, "data/slpl00a.anm", 0x156));
    MUST(Anm_Load(0x21, "data/slpl00b.anm", 0x157));
    MUST(Anm_Load(0x22, "data/slpl01a.anm", 0x158));
    MUST(Anm_Load(0x23, "data/slpl01b.anm", 0x159));
    Menu_StartSprites(0x50, 0x150, 0x10, true);
    return OK;
}

static void M_ClearOtherPair(const int32_t first, const int32_t keep)
{
    for (int32_t i = 0; i < 2; i++) {
        if (i != keep) {
            Menu_GetSprite(first + i * 2)->pending_interrupt = 0;
            Menu_GetSprite(first + i * 2 + 1)->pending_interrupt = 0;
        }
    }
}

static void M_OpenDifficulty(M_SELECT *const select)
{
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA) {
        Menu_Interrupt(6);
        select->cursor = g_Settings->difficulty;
    } else {
        Menu_Interrupt(0x12);
        select->cursor = 0;
    }
}

static CHAIN_STATUS M_DifficultyUpdate(M_SELECT *const select)
{
    ANM_VM *const extra = Menu_GetSprite(0x55);
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA) {
        Menu_MoveCursor(&select->cursor, 4);
        for (int32_t i = 0; i < 4; i++) {
            ANM_VM *const entry = Menu_GetSprite(0x51 + i);
            if (i != select->cursor) {
                entry->color = COLOR_ARGB(0x60, 0xff, 0xff, 0xff);
                entry->pos_offset = (VEC3) {};
                entry->fade_time = 0;
            } else {
                entry->color = COLOR_WHITE;
                entry->pos_offset = (VEC3) { -6.0f, -6.0f, 0.0f };
            }
        }
        extra->visible = false;
    } else {
        for (int32_t i = 0; i < 4; i++) {
            Menu_GetSprite(0x51 + i)->visible = false;
        }
        extra->color = COLOR_WHITE;
        extra->pos_offset = (VEC3) { -6.0f, -6.0f, 0.0f };
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Menu_Interrupt(4);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        int32_t cursor = 1;
        if (g_Session->run.difficulty < DIFFICULTY_EXTRA) {
            Settings_SetDifficulty(select->cursor);
            cursor = g_Session->run.in_practice ? 2 : 0;
        }
        Menu_SetReturn(MENU_RETURN_CLOSE, cursor);
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return CHAIN_CONTINUE;
    }
    select->state = M_STATE_CHARACTER;
    select->frames = 0;
    Menu_Interrupt(7);
    Sound_PlayEffect(SOUND_EFFECT_OK);
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA) {
        Menu_GetSprite(select->cursor + 0x51)->pending_interrupt = 8;
        Session_SetDifficulty(select->cursor);
        select->cursor = g_Session->run.character;
    } else {
        Menu_GetSprite(0x55)->pending_interrupt = 8;
        Session_SetDifficulty(DIFFICULTY_EXTRA);
        select->cursor = Progress_IsExtraUnlocked(g_Session->run.character * 2)
                || Progress_IsExtraUnlocked(g_Session->run.character * 2 + 1)
            ? g_Session->run.character
            : 1 - g_Session->run.character;
    }
    Settings_SetDifficulty(g_Session->run.difficulty);
    M_ClearOtherPair(0x56, select->cursor);
    return CHAIN_CONTINUE;
}

static bool M_CharacterLocked(const int32_t character)
{
    return g_Session->run.difficulty == DIFFICULTY_EXTRA
        && !Progress_IsExtraUnlocked(character * 2)
        && !Progress_IsExtraUnlocked(character * 2 + 1);
}

static void M_ShowCharacters(
    M_SELECT *const select, const int16_t chosen, const int16_t other)
{
    for (int32_t i = 0; i < 2; i++) {
        const int16_t interrupt = i == select->cursor ? chosen : other;
        Menu_GetSprite(0x56 + i * 2)->pending_interrupt = interrupt;
        Menu_GetSprite(0x56 + i * 2 + 1)->pending_interrupt = interrupt;
    }
}

static CHAIN_STATUS M_CharacterUpdate(M_SELECT *const select)
{
    if (select->frames < 30) {
        return CHAIN_CONTINUE;
    }
    // Left moves the cursor forward and right moves it back. A locked
    // character on the left skips the check of right in that calc.
    bool skip_right = false;
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        select->cursor = (select->cursor + 1) % 2;
        if (M_CharacterLocked(select->cursor)) {
            select->cursor = (select->cursor + 1) % 2;
            skip_right = true;
        } else {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
            M_ShowCharacters(select, 9, 0xc);
        }
    }
    if (!skip_right && Buttons_IsRepeated(BUTTONS_MASK_right)) {
        select->cursor = (select->cursor + 1) % 2;
        if (M_CharacterLocked(select->cursor)) {
            select->cursor = (select->cursor + 1) % 2;
        } else {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
            M_ShowCharacters(select, 10, 0xb);
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        select->state = M_STATE_DIFFICULTY;
        select->frames = 0;
        M_OpenDifficulty(select);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        return CHAIN_CONTINUE;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return CHAIN_CONTINUE;
    }
    select->state = M_STATE_SHOT;
    select->frames = 0;
    Menu_Interrupt(0xd);
    Menu_GetSprite(g_Session->run.difficulty + 0x51)->pending_interrupt = 0;
    M_ClearOtherPair(0x56, select->cursor);
    M_ClearOtherPair(0x5c, select->cursor);
    Session_SetCharacter((uint8_t)select->cursor);
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA
        || Progress_IsExtraUnlocked(
            g_Session->run.character * 2 + g_Session->run.shot_type)) {
        select->cursor = g_Session->run.shot_type;
    } else {
        select->cursor = 1 - g_Session->run.shot_type;
    }
    Sound_PlayEffect(SOUND_EFFECT_OK);
    return CHAIN_CONTINUE;
}

// Starts a game from the selects and leaves the title. The Extra stage and
// practice always start with two lives and three bombs.
static CHAIN_STATUS M_StartGame(void)
{
    Session_SetLives((int8_t)g_Settings->lives);
    Session_SetBombs((int8_t)g_Settings->bombs);
    if (g_Session->run.difficulty == DIFFICULTY_EXTRA
        || g_Session->run.in_practice) {
        Session_SetLives(2);
        Session_SetBombs(3);
    }
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Sound_PlayEffect(SOUND_EFFECT_OK);
    Sound_StopMusic();
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static void M_BackToSelects(const int16_t interrupt)
{
    Menu_Interrupt(interrupt);
    Menu_GetSprite(g_Session->run.difficulty + 0x51)->pending_interrupt = 0;
    M_ClearOtherPair(0x56, g_Session->run.character);
    M_ClearOtherPair(0x5c, g_Session->run.character);
}

static CHAIN_STATUS M_ShotUpdate(M_SELECT *const select)
{
    Menu_MoveCursor(&select->cursor, 2);
    if (g_Session->run.difficulty == DIFFICULTY_EXTRA
        && !Progress_IsExtraUnlocked(
            g_Session->run.character * 2 + select->cursor)) {
        select->cursor = 1 - select->cursor;
    }
    for (int32_t i = 0; i < 2; i++) {
        Menu_GetSprite(0x5c + i * 2 + 1)->color_op = true;
    }
    for (int32_t i = 0; i < 2; i++) {
        ANM_VM *const vm =
            Menu_GetSprite(g_Session->run.character * 2 + 0x5c + i);
        vm->color_op = true;
        vm->shown = true;
        if (i != select->cursor) {
            vm->color = COLOR_ARGB(0xa0, 0xd0, 0xd0, 0xd0);
            vm->pos_offset = (VEC3) {};
        } else {
            vm->color = COLOR_WHITE;
            vm->pos_offset = (VEC3) { -6.0f, -6.0f, 0.0f };
        }
    }
    if (select->frames < 30) {
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        select->state = M_STATE_CHARACTER;
        select->frames = 0;
        Menu_Interrupt(7);
        M_ClearOtherPair(0x5c, g_Session->run.character);
        Menu_GetSprite(g_Session->run.difficulty + 0x51)->pending_interrupt = 0;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Session_SetShotType((uint8_t)select->cursor);
        select->cursor = g_Session->run.character;
        M_ClearOtherPair(0x56, select->cursor);
        return CHAIN_CONTINUE;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return CHAIN_CONTINUE;
    }
    Session_SetShotType((uint8_t)select->cursor);
    if (!g_Session->run.in_practice) {
        Session_SetStage(g_Session->run.difficulty < DIFFICULTY_EXTRA ? 0 : 6);
        return M_StartGame();
    }
    select->state = M_STATE_PRACTICE_STAGE;
    select->frames = 0;
    M_BackToSelects(0x13);
    select->cursor = g_Session->run.last_practice_stage;
    if (select->cursor >= M_PracticeStages()) {
        select->cursor = 0;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_PracticeStageUpdate(M_SELECT *const select)
{
    Menu_MoveCursor(&select->cursor, M_PracticeStages());
    if (select->frames < 30) {
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        select->state = M_STATE_SHOT;
        select->frames = 0;
        M_BackToSelects(0xd);
        select->cursor = g_Session->run.shot_type;
        Sound_PlayEffect(SOUND_EFFECT_OK);
        return CHAIN_CONTINUE;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return CHAIN_CONTINUE;
    }
    Session_SetPracticeStage(select->cursor);
    return M_StartGame();
}

static void M_DrawPracticeScores(const M_SELECT *const select)
{
    if (select->state != M_STATE_PRACTICE_STAGE) {
        return;
    }
    VEC3 pos = { 320.0f, 200.0f, 0.0f };
    const uint32_t fade =
        select->frames < 30 ? (uint32_t)(select->frames * 255 / 30) : 255;
    const int32_t stages = M_PracticeStages();
    for (int32_t i = 0; i < stages; i++) {
        if (i == select->cursor) {
            Ascii_SetColor(fade << 24 | 0xc0f0f0);
        } else {
            Ascii_SetColor((fade >> 1) << 24 | 0x80c0c0);
        }
        Ascii_AddFormat(
            pos, g_Strings[STRING_MENU_PRACTICE_SCORE], i + 1,
            g_Progress->practice[M_Shot()][i][g_Session->run.difficulty].score);
        pos.y += 24.0f;
    }
    Ascii_SetColor(COLOR_WHITE);
}

static const M_MENU_STRATEGY m_Difficulty = {
    .update = M_DifficultyUpdate,
};

static const M_MENU_STRATEGY m_Character = {
    .update = M_CharacterUpdate,
};

static const M_MENU_STRATEGY m_Shot = {
    .update = M_ShotUpdate,
};

static const M_MENU_STRATEGY m_PracticeStage = {
    .update = M_PracticeStageUpdate,
};

static const M_MENU_STRATEGY *const m_Menus[] = {
    [M_STATE_DIFFICULTY] = &m_Difficulty,
    [M_STATE_CHARACTER] = &m_Character,
    [M_STATE_SHOT] = &m_Shot,
    [M_STATE_PRACTICE_STAGE] = &m_PracticeStage,
};

static CHAIN_STATUS M_Update(void)
{
    M_SELECT *const select = &m_Select;
    const CHAIN_STATUS status = m_Menus[select->state]->update(select);
    select->frames++;
    return status;
}

static void M_Draw(void)
{
    M_DrawPracticeScores(&m_Select);
}

// Loads the selects over the title screen and opens the difficulty
// select, or after a failed load pops itself and the title, which quits,
// as the original does.
static RESULT M_Begin(const SCENE from)
{
    const RESULT result = M_LoadSelectResources();
    if (!IS_OK(result)) {
        Scene_Notify(SCENE_EVENT_DONE);
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return result;
    }
    memset(&m_Select, 0, sizeof(m_Select));
    m_Select.state = M_STATE_DIFFICULTY;
    M_OpenDifficulty(&m_Select);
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
