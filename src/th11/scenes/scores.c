#include "th11/scenes/scores.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/scenes/title.h"
#include "th11/sound.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 54
#define M_LAYER 22
#define M_FRAME_SCRIPT 92
#define M_BACKDROP_SCRIPT 100
#define M_PORTRAIT_SCRIPT 150
#define M_SHOT_SCRIPT 152
#define M_DIFFICULTY_SCRIPT 158
#define M_LEFT_ARROW_SCRIPT 166
#define M_RIGHT_ARROW_SCRIPT 167
#define M_UP_ARROW_SCRIPT 168
#define M_DOWN_ARROW_SCRIPT 169
#define M_FOOTER_SCRIPT 18
#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 6
#define M_END 1
#define M_PRESSED 2
#define M_TEXT_SLOT 0
#define M_ROW_SCRIPT 25
#define M_ROWS 10

typedef enum {
    M_PHASE_INIT,
    M_PHASE_OPEN,
    M_PHASE_BROWSE,
    M_PHASE_LEAVE,
} M_PHASE;

typedef struct {
    int64_t value;
    struct tm calendar;
    bool valid;
} M_DATE;

typedef struct {
    ANM_ID footer;
    ANM_ID rows[M_ROWS];
} M_BOARD;

static M_BOARD m_Board;
static M_DATE m_Dates[SCORE_SHOT_COUNT][SCORE_DIFFICULTY_COUNT][M_ROWS];
static int32_t m_SequencePosition;
static int32_t m_SequenceFrames;
static const uint16_t m_Sequence[] = {
    22, 4, 28, 12, 15, 18, 25, 8, 5, 8, 8, 21,
};

static const int32_t m_FixedScripts[] = {
    M_LEFT_ARROW_SCRIPT,
    M_RIGHT_ARROW_SCRIPT,
    M_UP_ARROW_SCRIPT,
    M_DOWN_ARROW_SCRIPT,
    163,
    164,
    165,
    170,
};

static const char *const m_StageNames[] = {
    "test   ", "Stage 1", "Stage 2", "Stage 3", "Stage 4",
    "Stage 5", "Stage 6", "Extra  ", "Clear  ", "ExClear",
};

static int32_t M_Selected(const MENU_CURSOR_KIND cursor)
{
    return g_Menu->cursors[cursor].selection;
}

static void M_EndRows(void)
{
    for (int32_t row = 0; row < M_ROWS; row++) {
        Anm_Interrupt(m_Board.rows[row], M_END);
        m_Board.rows[row] = 0;
    }
}

static void M_Refresh(void)
{
    const int32_t shot = M_Selected(MENU_CURSOR_PRIMARY);
    const int32_t difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    int32_t skip = (M_Selected(MENU_CURSOR_TERTIARY) - 1) * M_ROWS;
    int32_t card = 0;
    for (; card < SPELL_CARD_COUNT && skip > 0; card++) {
        if (Saves_GetSpellCardDifficulty(card) == difficulty) {
            skip--;
        }
    }
    for (int32_t row = 0; row < M_ROWS; row++) {
        while (card < SPELL_CARD_COUNT
               && Saves_GetSpellCardDifficulty(card) != difficulty) {
            card++;
        }
        ANM_VM *const vm = Anm_Find(m_Board.rows[row]);
        if (vm == nullptr) {
            m_Board.rows[row] = 0;
            if (card < SPELL_CARD_COUNT) {
                card++;
            }
            continue;
        }
        if (card >= SPELL_CARD_COUNT) {
            Result_Log(
                Anm_RenderText(
                    vm, ANM_TEXT_CENTER, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0,
                    " "),
                LOG_LEVEL_WARNING);
            continue;
        }
        const SPELL_CARD_HISTORY *const total =
            &g_Progress->records[SCORE_ALL_SHOTS].spell_cards[card];
        const SPELL_CARD_HISTORY *const history =
            &g_Progress->records[shot].spell_cards[card];
        if (total->attempts != 0) {
            char name[SPELL_CARD_NAME_BYTES + 1];
            const uint8_t *const end =
                memchr(total->name, 0, sizeof(total->name));
            size_t length = end != nullptr //
                ? (size_t)(end - total->name)
                : sizeof(total->name);
            memcpy(name, total->name, length);
            if (length < 42) {
                memset(name + length, ' ', 42 - length);
                length = 42;
            }
            name[length] = 0;
            char *decoded = nullptr;
            if (Result_Log(
                    Cp932_Decode(name, length, &decoded), LOG_LEVEL_WARNING)) {
                Result_Log(
                    Anm_RenderTextFmt(
                        vm, ANM_TEXT_CENTER, 0,
                        history->captures != 0 ? 0xffff80 : 0xefefef, 0,
                        ANM_TEXT_GOTHIC, 0, "No.%3d %s %4d/%4d", card + 1,
                        decoded, history->captures, history->attempts),
                    LOG_LEVEL_WARNING);
            } else {
                Result_Log(
                    Anm_RenderText(
                        vm, ANM_TEXT_CENTER, 0, 0x808080, 0, ANM_TEXT_GOTHIC, 0,
                        " "),
                    LOG_LEVEL_WARNING);
            }
            Mem_Free(decoded);
        } else {
            Result_Log(
                Anm_RenderTextFmt(
                    vm, ANM_TEXT_CENTER, 0, 0x808080, 0, ANM_TEXT_GOTHIC, 0,
                    "No.%3d ？？？？？？？？？？？？？？？？？？？？？ %4d/%4d",
                    card + 1, history->captures, history->attempts),
                LOG_LEVEL_WARNING);
        }
        card++;
    }
}

static bool M_Watched(const uint16_t key)
{
    return (key >= 4 && key <= 43) || (key >= 45 && key <= 56 && key != 50)
        || key == 85 || key == 224 || key == 225 || key == 226 || key == 229;
}

static void M_Unlock(void)
{
    if (M_Selected(MENU_CURSOR_PRIMARY) != 3
        || M_Selected(MENU_CURSOR_SECONDARY) != SCORE_DIFFICULTY_EXTRA) {
        return;
    }
    if (Buttons_IsPressed(0x80103)) {
        m_SequencePosition = 0;
        m_SequenceFrames = 0;
    }
    const uint16_t key = Buttons_GetKeyPress();
    if (m_SequencePosition >= (int32_t)ARRAY_SIZE(m_Sequence)) {
        Progress_OpenAllPractice();
        Sound_PlayEffect(44);
        m_SequencePosition = 0;
    } else if (key == m_Sequence[m_SequencePosition]) {
        m_SequencePosition++;
        m_SequenceFrames = 0;
    } else if (M_Watched(key)) {
        m_SequencePosition = 0;
    }
    m_SequenceFrames++;
    if (m_SequenceFrames > 300) {
        m_SequencePosition = 0;
        m_SequenceFrames = 0;
    }
}

static void M_Open(void)
{
    memset(&m_Board, 0, sizeof(m_Board));
    Menu_SetCount(MENU_CURSOR_PRIMARY, SCORE_SHOT_COUNT);
    Menu_Select(MENU_CURSOR_PRIMARY, 0);
    Menu_SetCount(MENU_CURSOR_SECONDARY, SCORE_DIFFICULTY_COUNT);
    Menu_Select(MENU_CURSOR_SECONDARY, 1);
    Menu_SetClamp(MENU_CURSOR_SECONDARY, false);
    Menu_SetCount(
        MENU_CURSOR_TERTIARY, (Saves_CountSpellCards(1) + 9) / 10 + 1);
    Menu_Select(MENU_CURSOR_TERTIARY, 0);
    Menu_SetClamp(MENU_CURSOR_TERTIARY, false);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Board.footer = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_FOOTER_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    Menu_Spawn(M_PORTRAIT_SCRIPT);
    Menu_Spawn(M_SHOT_SCRIPT);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + 1);
    for (size_t i = 0; i < ARRAY_SIZE(m_FixedScripts); i++) {
        Menu_Spawn(m_FixedScripts[i]);
    }
    Menu_SetPhase(M_PHASE_OPEN);
}

static void M_Browse(void)
{
    const int32_t difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    const int32_t shot = M_Selected(MENU_CURSOR_PRIMARY);
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, -1);
        Menu_InterruptNow(M_UP_ARROW_SCRIPT, M_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, 1);
        Menu_InterruptNow(M_DOWN_ARROW_SCRIPT, M_PRESSED);
    }
    const int32_t current_difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    if (difficulty != current_difficulty) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        Menu_Release(M_DIFFICULTY_SCRIPT + difficulty);
        Menu_Spawn(M_DIFFICULTY_SCRIPT + current_difficulty);
        if (M_Selected(MENU_CURSOR_TERTIARY) > 0) {
            Menu_Select(MENU_CURSOR_TERTIARY, 1);
            M_Refresh();
        }
        Menu_SetCount(
            MENU_CURSOR_TERTIARY,
            (Saves_CountSpellCards(current_difficulty) + 9) / 10 + 1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
        Menu_InterruptNow(M_LEFT_ARROW_SCRIPT, M_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
        Menu_InterruptNow(M_RIGHT_ARROW_SCRIPT, M_PRESSED);
    }
    const int32_t current_shot = M_Selected(MENU_CURSOR_PRIMARY);
    if (shot != current_shot) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        if (shot / 3 != current_shot / 3) {
            Menu_Release(M_PORTRAIT_SCRIPT + shot / 3);
            Menu_Spawn(M_PORTRAIT_SCRIPT + current_shot / 3);
        }
        Menu_Release(M_SHOT_SCRIPT + shot);
        Menu_Spawn(M_SHOT_SCRIPT + current_shot);
        if (M_Selected(MENU_CURSOR_TERTIARY) > 0) {
            M_Refresh();
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (M_Selected(MENU_CURSOR_TERTIARY) == 0) {
            for (int32_t row = 0; row < M_ROWS; row++) {
                m_Board.rows[row] = Anm_Spawn(
                    ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, M_ROW_SCRIPT + row,
                    M_LAYER);
            }
        }
        Menu_MoveCursorBy(MENU_CURSOR_TERTIARY, 1);
        if (M_Selected(MENU_CURSOR_TERTIARY) == 0) {
            M_EndRows();
        } else {
            M_Refresh();
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    M_Unlock();
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Menu_SetPhase(M_PHASE_LEAVE);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Menu_Release(M_DIFFICULTY_SCRIPT + current_difficulty);
        Menu_Release(M_SHOT_SCRIPT + current_shot);
        Menu_Release(M_PORTRAIT_SCRIPT + current_shot / 3);
        for (size_t i = 0; i < ARRAY_SIZE(m_FixedScripts); i++) {
            Menu_Release(m_FixedScripts[i]);
        }
        M_EndRows();
    }
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    Title_UpdateTimers();
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_INIT:
        M_Open();
        break;
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_BROWSE);
        }
        break;
    case M_PHASE_BROWSE:
        M_Browse();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            Menu_Release(M_BACKDROP_SCRIPT);
            Menu_Release(M_FRAME_SCRIPT);
            Anm_Interrupt(m_Board.footer, M_END);
            m_Board.footer = 0;
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_SCORES
        || g_Menu->phase != M_PHASE_BROWSE) {
        return;
    }
    const int32_t shot = M_Selected(MENU_CURSOR_PRIMARY);
    const int32_t difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    const SCORE_RECORD *const record = &g_Progress->records[shot];
    Ascii_SetShadow(true);
    if (M_Selected(MENU_CURSOR_TERTIARY) == 0) {
        for (int32_t row = 0; row < M_ROWS; row++) {
            const HIGH_SCORE *const entry =
                &record->high_scores[difficulty][row];
            char name[HIGH_SCORE_NAME_BYTES + 1];
            memcpy(name, entry->name, HIGH_SCORE_NAME_BYTES);
            name[HIGH_SCORE_NAME_BYTES] = 0;
            const uint32_t shade = (uint32_t)(0xff - row * 0x10);
            Ascii_SetColor(COLOR_ARGB(0xff, shade, shade, 0xff));
            const VEC3 pos = { 48, (float)(160 + row * 18), 0 };
            const M_DATE *const date = &m_Dates[shot][difficulty][row];
            if (entry->date != 0 && date->value == entry->date && date->valid) {
                const struct tm *const calendar = &date->calendar;
                const size_t stage =
                    entry->stage < ARRAY_SIZE(m_StageNames) ? entry->stage : 0;
                Ascii_AddFormat(
                    pos,
                    "%2d  %s  %9ld%d  %.4d/%.2d/%.2d %.2d:%.2d  %s  %2.1f%%",
                    row + 1, name, (long)entry->score, (int8_t)entry->continues,
                    calendar->tm_year + 1900, calendar->tm_mon + 1,
                    calendar->tm_mday, calendar->tm_hour, calendar->tm_min,
                    m_StageNames[stage], (double)entry->slowdown);
            } else {
                Ascii_AddFormat(
                    pos, "%2d  %s  %9ld%d  ----/--/-- --:--  Stage -  ---%%",
                    row + 1, name, (long)entry->score,
                    (int8_t)entry->continues);
            }
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    const int32_t frames = record->play_frames;
    Ascii_AddFormat((VEC3) { 328, 378, 0 }, "    %5d", record->play_count);
    Ascii_AddFormat(
        (VEC3) { 328, 396, 0 }, "%3d:%.2d:%.2d", frames / 216000,
        frames / 3600 % 60, frames / 60 % 60);
    Ascii_AddFormat(
        (VEC3) { 328, 414, 0 }, "    %5d", record->clears[difficulty]);
    Ascii_SetShadow(false);
}

const SCENE_STRATEGY g_SceneScores = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

void Scores_Reset(void)
{
    memset(&m_Board, 0, sizeof(m_Board));
    memset(m_Dates, 0, sizeof(m_Dates));
    m_SequencePosition = 0;
    m_SequenceFrames = 0;
}

void Scores_UpdateDates(void)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
             difficulty++) {
            for (int32_t row = 0; row < M_ROWS; row++) {
                M_DATE *const cached = &m_Dates[shot][difficulty][row];
                const int64_t value =
                    g_Progress->records[shot].high_scores[difficulty][row].date;
                if (cached->value == value) {
                    continue;
                }
                cached->value = value;
                cached->valid = false;
                const time_t date = (time_t)value;
                if (value == 0 || (int64_t)date != value) {
                    continue;
                }
                const struct tm *const calendar = localtime(&date);
                if (calendar != nullptr
                    && calendar->tm_year <= INT32_MAX - 1900) {
                    cached->calendar = *calendar;
                    cached->valid = true;
                }
            }
        }
    }
}
