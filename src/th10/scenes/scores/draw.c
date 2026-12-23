#include "th10/scenes/scores/draw.h"

#include "th10/ascii.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/scenes/scores/state.h"
#include "th10/strings.h"

#include "core/base/color.h"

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
// Name the glyphs of the font that show space, back and end.
#define M_SPACE_GLYPH 0x81
#define M_BACK_GLYPH 0x7f
#define M_END_GLYPH 0x80

static const char *M_GetStageName(const int32_t stage)
{
    const int32_t last = STRING_STAGE_EXTRA_CLEAR - STRING_STAGE_TEST;
    const int32_t index = stage >= 0 && stage <= last ? stage : last;
    return g_Strings[STRING_STAGE_TEST + index];
}

static void M_DrawHighScores(const SCORE_RECORD *const record)
{
    const int32_t difficulty = g_ScoresBoard->difficulty.selection;
    VEC3 pos = { M_ROW_X, M_ROW_Y, 0.0f };
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        const HIGH_SCORE *const entry = &record->high_scores[difficulty][row];
        const uint8_t shade = (uint8_t)(0xff - row * M_ROW_SHADE_STEP);
        Ascii_SetColor(COLOR_ARGB(0xff, shade, shade, 0xff));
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

// Queues the name with the cursor after it at pos, and the grid below the
// play area's middle.
static void M_DrawName(const VEC3 pos)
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
    VEC3 cell_pos = { M_GRID_X, M_GRID_Y, 0.0f };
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
            cell_pos.x = M_GRID_X;
            cell_pos.y += M_GRID_ROW_HEIGHT;
        } else {
            cell_pos.x += M_CELL_WIDTH;
        }
    }
}

void Scores_DrawEntry(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    if (board->entry < 0) {
        return;
    }
    const HIGH_SCORE *const list = board->run_list;
    Ascii_SetInPlayArea(true);
    Ascii_AddString(
        (VEC3) { M_ENTRY_X, M_ENTRY_HEADER_Y, 0.0f },
        g_Strings[STRING_NAME_ENTRY_HEADER]);
    const float name_y = M_ENTRY_LIST_Y + (float)board->entry * M_ROW_HEIGHT;
    M_DrawName((VEC3) { M_ENTRY_NAME_X, name_y, 0.0f });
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
    Ascii_SetInPlayArea(false);
}
