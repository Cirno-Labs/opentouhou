#include "th09/scenes/scores.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/buttons.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/sound.h"
#include "th09/strings.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
// The tables list the first 14 characters, as the story select does.
#define M_LISTED_COUNT 14
#define M_STORY_COUNT 14
#define M_OPEN_FRAMES 8
#define M_FADE_FRAMES 30
// The title menu's entry that the tables go back to.
#define M_RESULT_ENTRY 4
// Numbers the menu's sprites of the characters' names, two apart.
#define M_NAMES 0x3c
#define M_CHEAT_LENGTH 10

typedef enum {
    M_SUB_ENTER,
    M_SUB_MENU,
} M_SUB_STATE;

typedef struct {
    M_SUB_STATE sub_state;
    int32_t input_lockout;
    // The entry of m_Characters at the cursor, and its character.
    int32_t cursor;
    int32_t character;
} M_SCORES;

// Holds a table's place, its title and the colour of its title.
typedef struct {
    float x;
    float y;
    STRING title;
    uint32_t rgb;
} M_TABLE;

// The characters in the order the tables list them.
static const int8_t m_Characters[SCORE_CHARACTER_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 9, 12, 13, 0, 0,
};

static const M_TABLE m_Tables[SCORE_DIFFICULTY_COUNT] = {
    { 102.0f, 80.0f, STRING_RESULT_DIFFICULTY_EASY, 0xd0ffd0 },
    { 358.0f, 80.0f, STRING_RESULT_DIFFICULTY_NORMAL, 0xd0ffd0 },
    { 102.0f, 192.0f, STRING_RESULT_DIFFICULTY_HARD, 0xfff0d0 },
    { 358.0f, 192.0f, STRING_RESULT_DIFFICULTY_LUNATIC, 0xffc0c0 },
    { 102.0f, 304.0f, STRING_RESULT_DIFFICULTY_EXTRA, 0xffc0f0 },
};

static const STRING m_RankNames[HIGH_SCORE_LIST_SIZE] = {
    STRING_RESULT_RANK_1ST, STRING_RESULT_RANK_2ND, STRING_RESULT_RANK_3RD,
    STRING_RESULT_RANK_4TH, STRING_RESULT_RANK_5TH,
};

// Holds the buttons of the code, each pressed alone.
static const uint16_t m_Cheat[M_CHEAT_LENGTH] = {
    BUTTONS_MASK_cheat,      BUTTONS_MASK_cheat,      BUTTONS_MASK_cheat,
    BUTTONS_MASK_unlock_end, BUTTONS_MASK_unlock_end, BUTTONS_MASK_unlock_end,
    BUTTONS_MASK_unlock_end, BUTTONS_MASK_quit,       BUTTONS_MASK_retry,
    BUTTONS_MASK_retry,
};

static M_SCORES m_Scores;
// Counts the buttons of the code pressed so far, kept while the game runs,
// as the original's.
static int32_t m_CheatProgress;

// Pops itself and the title after a file failed to load, which quits.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_CONTINUE;
}

// Shows count entries from first, stride apart, with interrupts 18 and 17.
static void M_SelectEntry(
    const int32_t chosen, const int32_t first, const int32_t count,
    const int32_t stride)
{
    for (int32_t i = first; i < first + count * stride; i += stride) {
        ANM_VM *const vm = Menu_GetSprite(i);
        Anm_SetSprite(vm, vm->base_sprite + 1);
        vm->pending_interrupt = 18;
    }
    ANM_VM *const vm = Menu_GetSprite(first + chosen * stride);
    Anm_SetSprite(vm, vm->base_sprite);
    vm->pending_interrupt = 17;
}

// Opens every character to play against, in the story and in the Extra
// story.
static void M_OpenAll(void)
{
    for (int32_t i = 0; i < SCORE_CHARACTER_COUNT; i++) {
        Progress_OpenVersus(i);
    }
    for (int32_t i = 0; i < M_STORY_COUNT; i++) {
        Progress_OpenStory(i);
        Progress_OpenExtra(i);
    }
}

// Counts a button of the code, or starts over on any other press.
static void M_UpdateCheat(void)
{
    const uint16_t pressed = g_Buttons[SIDE_SHARED].pressed;
    if ((pressed & m_Cheat[m_CheatProgress]) != 0) {
        m_CheatProgress++;
    } else if (pressed != 0) {
        m_CheatProgress = 0;
    }
    if (m_CheatProgress >= M_CHEAT_LENGTH) {
        M_OpenAll();
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        m_CheatProgress = 0;
    }
}

// Moves the cursor among the listed characters, onto one that the story or
// the Extra story opened. The original reads both lists by the entry, not
// by its character.
static void M_MoveCursor(M_SCORES *const scores)
{
    const int32_t moved = Menu_MoveCursorLR(&scores->cursor, M_LISTED_COUNT);
    if (moved == 0) {
        return;
    }
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    while (stats->story_open[scores->cursor] == 0
           && stats->extra_open[scores->cursor] == 0) {
        scores->cursor += moved;
        if (scores->cursor < 0) {
            scores->cursor += SCORE_CHARACTER_COUNT;
        }
        if (scores->cursor >= SCORE_CHARACTER_COUNT) {
            scores->cursor -= SCORE_CHARACTER_COUNT;
        }
    }
    scores->character = m_Characters[scores->cursor];
    M_SelectEntry(scores->character, M_NAMES, SCORE_CHARACTER_COUNT, 2);
}

static CHAIN_STATUS M_Update(void)
{
    M_SCORES *const scores = &m_Scores;
    switch (scores->sub_state) {
    case M_SUB_ENTER:
        if (scores->input_lockout == 0) {
            const RESULT result = Anm_LoadSurface(0, "title/result00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
            Menu_Interrupt(16);
            Menu_StepSprites();
            M_SelectEntry(m_Characters[0], M_NAMES, SCORE_CHARACTER_COUNT, 2);
            Menu_HideHelp();
        }
        if (scores->input_lockout == M_OPEN_FRAMES) {
            scores->sub_state = M_SUB_MENU;
        }
        break;
    case M_SUB_MENU:
        M_UpdateCheat();
        M_MoveCursor(scores);
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            Menu_SetReturn(MENU_RETURN_MENU, M_RESULT_ENTRY);
            Scene_Notify(SCENE_EVENT_DONE);
            return CHAIN_CONTINUE;
        }
        break;
    }
    scores->input_lockout++;
    return CHAIN_CONTINUE;
}

static void M_DrawTable(
    const M_TABLE *const table, const HIGH_SCORE_LIST *const list,
    const uint32_t alpha, const bool lit, const int32_t rank)
{
    VEC3 pos = { table->x, table->y, 0.0f };
    Ascii_SetColor(lit ? (alpha << 24) | table->rgb : 0xff808080);
    Ascii_AddString(pos, g_Strings[table->title]);
    pos.y += 16.0f;
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list->entries[i];
        Ascii_SetColor(
            lit //
                ? (alpha << 24) | (rank == i ? 0xfff0ef : 0xc0f0ff)
                : (alpha << 24) | 0x809090);
        // The original shows byte 0x2b of the entry after the score.
        Ascii_AddFormat(
            pos, g_Strings[STRING_RESULT_ENTRY], g_Strings[m_RankNames[i]],
            (const char *)entry->name, (int32_t)entry->score,
            (int8_t)entry->continues_used);
        pos.y += 16.0f;
    }
}

void Scores_DrawTables(
    const int32_t character, const int32_t frames, const int32_t difficulty,
    const int32_t rank)
{
    const uint32_t alpha =
        frames < M_FADE_FRAMES ? (uint32_t)(frames * 255 / M_FADE_FRAMES) : 255;
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        const HIGH_SCORE_LIST *const list =
            &g_Progress->high_scores[d][character];
        M_DrawTable(
            &m_Tables[d], list, alpha, difficulty < 0 || difficulty == d,
            difficulty == d ? rank : -1);
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetScale(1.0f, 1.0f);
}

static void M_Draw(void)
{
    Scores_DrawTables(m_Scores.character, m_Scores.input_lockout, -1, -1);
}

static RESULT M_Init(void)
{
    m_CheatProgress = 0;
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Scores, 0, sizeof(m_Scores));
    return OK;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneScores = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
