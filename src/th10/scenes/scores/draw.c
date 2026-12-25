#include "th10/scenes/scores/draw.h"

#include "th10/ascii.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/saves.h"
#include "th10/scenes/scores/state.h"
#include "th10/session.h"
#include "th10/strings.h"

#include "core/base/color.h"
#include "core/base/utils.h"

#include <time.h>

#define M_ROW_X 48.0f
#define M_ROW_Y 160.0f
#define M_ROW_HEIGHT 18.0f
#define M_STATS_X 328.0f
#define M_PLAYS_Y 378.0f
#define M_PLAY_TIME_Y 396.0f
#define M_CLEARS_Y 414.0f
#define M_ROW_SHADE_STEP 0x10
#define M_FRAMES_PER_HOUR 216000
#define M_FRAMES_PER_MINUTE 3600
#define M_FRAMES_PER_SECOND 60

#define M_ENTRY_X 48.0f
#define M_ENTRY_HEADER_Y 64.0f
#define M_ENTRY_NAME_X 75.0f
#define M_ENTRY_LIST_Y 96.0f
#define M_GRID_X 112.0f
#define M_GRID_Y 320.0f
#define M_GRID_ROW_HEIGHT 16.0f
#define M_CELL_WIDTH 18.0f
#define M_GLYPH_WIDTH 9.0f
#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_DIM COLOR_ARGB(0xff, 0x80, 0x80, 0x80)
#define M_SLOTS_X 48.0f
#define M_SLOTS_Y 64.0f
#define M_SLOT_HEIGHT 15.0f
#define M_SAVE_NAME_X 102.0f
#define M_SAVE_NAME_Y 224.0f
#define M_SLIDE_CALCS 10
#define M_TITLE_SLOTS_X 58.0f
#define M_TITLE_SLOTS_Y 80.0f
#define M_TITLE_NAME_X 112.0f
#define M_TITLE_NAME_Y 240.0f
#define M_TITLE_GRID_X 212.0f
#define M_TITLE_GRID_Y 360.0f
#define M_TITLE_ENTRY_NAME_X 84.0f
#define M_TITLE_ENTRY_DIM COLOR_ARGB(0xff, 0x40, 0x40, 0x40)
// Name the glyphs of the font that show space, back and end.
#define M_SPACE_GLYPH 0x81
#define M_BACK_GLYPH 0x7f
#define M_END_GLYPH 0x80

// Holds the name of each stage of a score, as 0x0047471c holds them: the
// Extra shares its name with the difficulty.
static const STRING m_StageNames[] = {
    STRING_STAGE_TEST,        STRING_STAGE_1,          STRING_STAGE_2,
    STRING_STAGE_3,           STRING_STAGE_4,          STRING_STAGE_5,
    STRING_STAGE_6,           STRING_DIFFICULTY_EXTRA, STRING_STAGE_CLEAR,
    STRING_STAGE_EXTRA_CLEAR,
};

static const char *M_GetStageName(const int32_t stage)
{
    const int32_t last = (int32_t)ARRAY_SIZE(m_StageNames) - 1;
    const int32_t index = stage >= 0 && stage <= last ? stage : last;
    return g_Strings[m_StageNames[index]];
}

// Queues the rows of list, each shaded by its place, or with highlight
// white and the others dark when it names a row.
static void M_DrawRows(const HIGH_SCORE *const list, const int32_t highlight)
{
    VEC3 pos = { M_ROW_X, M_ROW_Y, 0.0f };
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        const HIGH_SCORE *const entry = &list[row];
        const uint8_t shade = (uint8_t)(0xff - row * M_ROW_SHADE_STEP);
        if (highlight < 0) {
            Ascii_SetColor(COLOR_ARGB(0xff, shade, shade, 0xff));
        } else {
            const bool run = row == highlight;
            Ascii_SetColor(run ? COLOR_WHITE : M_TITLE_ENTRY_DIM);
        }
        if (entry->date != 0) {
            const time_t date = entry->date;
            const struct tm *const local = localtime(&date);
            Ascii_AddFormat(
                pos, g_Strings[STRING_RESULT_ENTRY], row + 1, entry->name,
                (long)entry->score, entry->continues, local->tm_year + 1900,
                local->tm_mon + 1, local->tm_mday, local->tm_hour,
                local->tm_min, M_GetStageName(entry->stage),
                (double)entry->slowdown);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_RESULT_ENTRY_EMPTY], row + 1, entry->name,
                (long)entry->score, entry->continues);
        }
        pos.y += M_ROW_HEIGHT;
    }
}

static void M_DrawHighScores(const SCORE_RECORD *const record)
{
    const int32_t difficulty = g_ScoresBoard->difficulty.selection;
    M_DrawRows(record->high_scores[difficulty], -1);
}

void Scores_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_SPELL_RECORD
        || g_Menu->phase != SCORES_PHASE_BROWSE) {
        return;
    }
    const int32_t shot = g_Menu->cursor.selection;
    const SCORE_RECORD *const record =
        Progress_GetRecord(shot / SHOT_TYPE_COUNT, shot % SHOT_TYPE_COUNT);
    Ascii_SetShadow(true);
    if (g_ScoresBoard->page.selection == 0) {
        M_DrawHighScores(record);
    }
    Ascii_SetColor(COLOR_WHITE);
    const int32_t frames = record->play_frames;
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_PLAYS_Y, 0.0f }, g_Strings[STRING_STATS_COUNT],
        record->play_count);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_PLAY_TIME_Y, 0.0f },
        g_Strings[STRING_STATS_PLAY_TIME], frames / M_FRAMES_PER_HOUR,
        frames / M_FRAMES_PER_MINUTE % 60, frames / M_FRAMES_PER_SECOND % 60);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_CLEARS_Y, 0.0f }, g_Strings[STRING_STATS_COUNT],
        record->clears[g_ScoresBoard->difficulty.selection]);
    Ascii_SetShadow(false);
}

// Queues the name with the cursor after it at pos, and the grid from
// grid_pos.
static void M_DrawName(const VEC3 pos, const VEC3 grid_pos)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    Ascii_AddFormat(pos, "%s", (const char *)board->name);
    VEC3 cursor = pos;
    const int32_t column = board->length < SCORES_NAME_LENGTH
        ? board->length
        : SCORES_NAME_LENGTH - 1;
    cursor.x += (float)column * M_GLYPH_WIDTH;
    Ascii_SetColor(M_HIGHLIGHT);
    Ascii_AddString(cursor, "_");
    VEC3 cell_pos = grid_pos;
    for (int32_t cell = 0; cell < SCORES_CELL_COUNT; cell++) {
        Ascii_SetColor(cell == board->cell ? M_HIGHLIGHT : M_DIM);
        char glyph = g_ScoresNameGrid[cell];
        if (cell == SCORES_SPACE_CELL) {
            glyph = (char)M_SPACE_GLYPH;
        } else if (cell == SCORES_BACK_CELL) {
            glyph = (char)M_BACK_GLYPH;
        } else if (cell == SCORES_END_CELL) {
            glyph = (char)M_END_GLYPH;
        }
        Ascii_AddFormat(cell_pos, "%c", glyph);
        if (cell % SCORES_GRID_COLUMNS == SCORES_GRID_COLUMNS - 1) {
            cell_pos.x = grid_pos.x;
            cell_pos.y += M_GRID_ROW_HEIGHT;
        } else {
            cell_pos.x += M_CELL_WIDTH;
        }
    }
}

// Queues the name entry over the title, as the original's (0x00433230):
// the rows of the run's list in the player data screen's form, the run's
// white and the others dark, then the name and the grid. Like the
// original, it shows nothing while the screen opens or leaves.
static void M_DrawTitleEntry(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    if (g_Menu->phase != SCORES_NAME_EDIT) {
        return;
    }
    Ascii_SetShadow(true);
    M_DrawRows(board->run_list, board->entry);
    const float name_y = M_ROW_Y + (float)board->entry * M_ROW_HEIGHT;
    const VEC3 grid_pos = { M_TITLE_GRID_X, M_TITLE_GRID_Y, 0.0f };
    Ascii_SetColor(COLOR_WHITE);
    M_DrawName((VEC3) { M_TITLE_ENTRY_NAME_X, name_y, 0.0f }, grid_pos);
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetShadow(false);
}

void Scores_DrawEntry(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    if (board->entry < 0) {
        return;
    }
    if (board->over_title) {
        M_DrawTitleEntry();
        return;
    }
    // Over the game, as the original's result rows (0x00422660), which
    // draw all their text in shadow.
    const HIGH_SCORE *const list = board->run_list;
    Ascii_SetInPlayArea(true);
    Ascii_SetShadow(true);
    Ascii_AddString(
        (VEC3) { M_ENTRY_X, M_ENTRY_HEADER_Y, 0.0f },
        g_Strings[STRING_NAME_ENTRY_HEADER]);
    const float name_y = M_ENTRY_LIST_Y + (float)board->entry * M_ROW_HEIGHT;
    const VEC3 grid_pos = { M_GRID_X, M_GRID_Y, 0.0f };
    M_DrawName((VEC3) { M_ENTRY_NAME_X, name_y, 0.0f }, grid_pos);
    VEC3 pos = { M_ENTRY_X, M_ENTRY_LIST_Y, 0.0f };
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        const HIGH_SCORE *const score = &list[row];
        Ascii_SetColor(row == board->entry ? M_HIGHLIGHT : M_DIM);
        if (score->date != 0) {
            const time_t date = score->date;
            const struct tm *const local = localtime(&date);
            Ascii_AddFormat(
                pos, g_Strings[STRING_NAME_ENTRY], row + 1,
                (const char *)score->name, (long)score->score, score->continues,
                local->tm_year % 100, local->tm_mon + 1, local->tm_mday,
                M_GetStageName(score->stage));
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_NAME_ENTRY_EMPTY], row + 1,
                (const char *)score->name, (long)score->score,
                score->continues);
        }
        pos.y += M_ROW_HEIGHT;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetShadow(false);
    Ascii_SetInPlayArea(false);
}

static const char *M_GetShotName(const int32_t character, const int32_t type)
{
    const int32_t last = STRING_SHOT_TYPE_MARISA_C - STRING_SHOT_TYPE_REIMU_A;
    const int32_t shot = CLAMP(character * SHOT_TYPE_COUNT + type, 0, last);
    return g_Strings[STRING_SHOT_TYPE_REIMU_A + shot];
}

static const char *M_GetDifficultyInitial(const int32_t difficulty)
{
    const int32_t last =
        STRING_DIFFICULTY_INITIAL_EXTRA - STRING_DIFFICULTY_INITIAL_EASY;
    return g_Strings
        [STRING_DIFFICULTY_INITIAL_EASY + CLAMP(difficulty, 0, last)];
}

static const char *M_GetShortStageName(const int32_t stage)
{
    const int32_t last = STRING_STAGE_SHORT_EXTRA_ALL - STRING_STAGE_SHORT_TEST;
    return g_Strings[STRING_STAGE_SHORT_TEST + CLAMP(stage, 0, last)];
}

static const char *M_GetDifficultyName(const int32_t difficulty)
{
    const int32_t last = STRING_DIFFICULTY_EXTRA - STRING_DIFFICULTY_EASY;
    return g_Strings[STRING_DIFFICULTY_EASY + CLAMP(difficulty, 0, last)];
}

static void M_DrawSlots(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    VEC3 pos = { M_SLOTS_X, M_SLOTS_Y, 0.0f };
    for (int32_t slot = 0; slot < SAVED_REPLAY_SLOT_COUNT; slot++) {
        Ascii_SetColor(slot == board->slot.selection ? M_HIGHLIGHT : M_DIM);
        const SAVED_REPLAY *const replay = Saves_GetSlot(slot);
        if (replay->valid) {
            const REPLAY_SUMMARY *const summary = &replay->summary;
            const time_t date = summary->date;
            const struct tm *const local = localtime(&date);
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], slot + 1,
                summary->name, local->tm_year % 100, local->tm_mon + 1,
                local->tm_mday,
                M_GetShotName(summary->character, summary->shot_type),
                M_GetDifficultyInitial(summary->difficulty),
                M_GetShortStageName(summary->last_stage));
        } else {
            Ascii_AddFormat(pos, g_Strings[STRING_REPLAY_SAVE_EMPTY], slot + 1);
        }
        pos.y += M_SLOT_HEIGHT;
    }
}

// Queues the name and the grid, and the row of the run that the replay
// holds, in the slot's place, which slides to the play area's middle by
// whole calcs of the save's own count, as the original's (0x00422660).
static void M_DrawSaveName(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    const int32_t slot = board->slot.selection;
    float y = M_SAVE_NAME_Y;
    if (board->frames < M_SLIDE_CALCS) {
        const float settled = M_SLOTS_Y + (float)slot * M_SLOT_HEIGHT;
        y = settled + (M_SAVE_NAME_Y - settled) * (float)board->frames * 0.1f;
    }
    const VEC3 grid_pos = { M_GRID_X, M_GRID_Y, 0.0f };
    M_DrawName((VEC3) { M_SAVE_NAME_X, y, 0.0f }, grid_pos);
    const time_t date = Saves_GetDate();
    const struct tm *const local = localtime(&date);
    Ascii_AddFormat(
        (VEC3) { M_SLOTS_X, y, 0.0f }, g_Strings[STRING_REPLAY_SAVE_CURSOR],
        slot + 1, local->tm_year % 100, local->tm_mon + 1, local->tm_mday,
        M_GetShotName(g_Session->run.character, g_Session->run.shot_type),
        M_GetDifficultyInitial(g_Session->run.difficulty),
        M_GetShortStageName(g_Session->run.stage));
}

// Queues the slots as the title's replay menu shows them.
static void M_DrawTitleSlots(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    VEC3 pos = { M_TITLE_SLOTS_X, M_TITLE_SLOTS_Y, 0.0f };
    for (int32_t slot = 0; slot < SAVED_REPLAY_SLOT_COUNT; slot++) {
        Ascii_SetColor(slot == board->slot.selection ? M_HIGHLIGHT : M_DIM);
        const SAVED_REPLAY *const replay = Saves_GetSlot(slot);
        if (replay->valid) {
            const REPLAY_SUMMARY *const summary = &replay->summary;
            const time_t date = summary->date;
            const struct tm *const local = localtime(&date);
            Ascii_AddFormat(
                pos, g_Strings[STRING_MENU_REPLAY], slot + 1, summary->name,
                local->tm_year % 100, local->tm_mon + 1, local->tm_mday,
                local->tm_hour, local->tm_min,
                M_GetShotName(summary->character, summary->shot_type),
                M_GetDifficultyName(summary->difficulty),
                M_GetShortStageName(summary->last_stage),
                (double)summary->slowdown);
        } else {
            Ascii_AddFormat(pos, g_Strings[STRING_MENU_REPLAY_EMPTY], slot + 1);
        }
        pos.y += M_SLOT_HEIGHT;
    }
}

// Queues the row of the cleared run in the slot's place, which slides to
// the middle of the screen by the phase's timer, which the title already
// stepped in this calc, then, once there, the name and the grid.
static void M_DrawTitleName(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    const int32_t slot = board->slot.selection;
    const float left = (float)M_SLIDE_CALCS - g_Menu->timer.elapsed;
    const bool sliding = left > 0.0f;
    VEC3 pos = { M_TITLE_SLOTS_X, M_TITLE_NAME_Y, 0.0f };
    if (sliding) {
        const float settled = M_TITLE_SLOTS_Y + (float)slot * M_SLOT_HEIGHT;
        pos.y += left * (settled - M_TITLE_NAME_Y) * 0.1f;
    }
    const time_t date = Saves_GetDate();
    const struct tm *const local = localtime(&date);
    const int32_t cleared = STRING_STAGE_SHORT_ALL - STRING_STAGE_SHORT_TEST;
    Ascii_AddFormat(
        pos, g_Strings[STRING_MENU_REPLAY], slot + 1, "        ",
        local->tm_year % 100, local->tm_mon + 1, local->tm_mday, local->tm_hour,
        local->tm_min,
        M_GetShotName(g_Session->run.character, g_Session->run.shot_type),
        M_GetDifficultyName(g_Session->run.difficulty),
        M_GetShortStageName(cleared), 0.0);
    if (sliding) {
        return;
    }
    Ascii_SetColor(COLOR_WHITE);
    const VEC3 grid_pos = { M_TITLE_GRID_X, M_TITLE_GRID_Y, 0.0f };
    M_DrawName((VEC3) { M_TITLE_NAME_X, M_TITLE_NAME_Y, 0.0f }, grid_pos);
}

// Queues the replay save over the title by the title's phase, as the
// original's (0x00433b30): nothing while it waits or leaves.
static void M_DrawTitleSave(void)
{
    const int32_t phase = g_Menu->phase;
    if (phase == SCORES_SAVE_PHASE_SLOTS) {
        Ascii_SetShadow(true);
        M_DrawTitleSlots();
        Ascii_SetShadow(false);
    } else if (phase == SCORES_SAVE_PHASE_NAME) {
        M_DrawTitleName();
    }
}

// Queues the replay save over the game over by its step, in shadow, as
// the original's result rows (0x00422660); it leaves at once, with no
// step of its own.
static void M_DrawGameOverSave(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    Ascii_SetInPlayArea(true);
    Ascii_SetShadow(true);
    if (board->save_step == SCORES_SAVE_SLOTS) {
        M_DrawSlots();
    } else {
        M_DrawSaveName();
    }
    Ascii_SetShadow(false);
    Ascii_SetInPlayArea(false);
}

void Scores_DrawReplaySave(void)
{
    if (g_ScoresBoard->over_title) {
        M_DrawTitleSave();
    } else {
        M_DrawGameOverSave();
    }
    Ascii_SetColor(COLOR_WHITE);
}
