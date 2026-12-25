#include "th01/scenes/name_entry.h"

#include "th01/assets/state.h"
#include "th01/black_out.h"
#include "th01/display/colors.h"
#include "th01/display/draw.h"
#include "th01/display/video.h"
#include "th01/high_scores.h"
#include "th01/input.h"
#include "th01/scenes/ending.h"
#include "th01/session.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "core/base/utils.h"

#include <string.h>

// One fullwidth letter of the table in UTF-8, and its NUL.
#define M_LETTER_SIZE 4

typedef enum {
    NAME_ENTRY_GAMEOVER,
    NAME_ENTRY_ENDING,
} NAME_ENTRY_CONTEXT;

typedef enum {
    NAME_ENTRY_FADE_WAIT,
    NAME_ENTRY_ENTRY_INPUT,
    NAME_ENTRY_ENTRY_DELAY,
    NAME_ENTRY_RELEASE,
    NAME_ENTRY_SWITCH, // after the ending, back to OP
    NAME_ENTRY_DONE,
} NAME_ENTRY_PHASE;

typedef struct {
    COLORS_FADE fade;
    VSYNC_WAIT wait;
    BLACK_OUT black_out;
    NAME_ENTRY_CONTEXT context;
    NAME_ENTRY_PHASE phase;
    int32_t difficulty;
    int32_t place;
    int32_t row;
    int32_t column;
    int32_t cursor;
    int32_t inputs;
    char slots[8][M_LETTER_SIZE];
} NAME_ENTRY_STATE;

static NAME_ENTRY_STATE m_NameEntry;

static const NAME_ENTRY_ASSETS *m_Assets;

static const STRING m_DifficultyLabels[] = {
    STRING_NAME_ENTRY_DIFFICULTY_EASY,
    STRING_NAME_ENTRY_DIFFICULTY_NORMAL,
    STRING_NAME_ENTRY_DIFFICULTY_HARD,
    STRING_NAME_ENTRY_DIFFICULTY_LUNATIC,
};

static const STRING m_Places[] = {
    STRING_NAME_ENTRY_RANK_1, STRING_NAME_ENTRY_RANK_2,
    STRING_NAME_ENTRY_RANK_3, STRING_NAME_ENTRY_RANK_4,
    STRING_NAME_ENTRY_RANK_5, STRING_NAME_ENTRY_RANK_6,
    STRING_NAME_ENTRY_RANK_7, STRING_NAME_ENTRY_RANK_8,
    STRING_NAME_ENTRY_RANK_9, STRING_NAME_ENTRY_RANK_10,
};

static const char *const m_Symbols[] = {
    "！", "？", "＃", "＆", "＊", "§", "☆",  "◆",  "∞",
    "∴",  "♂",  "♀",  "…",  "“",  "”", "／", "．", "・",
};

static const STRING m_Headers[] = {
    STRING_NAME_ENTRY_HEADER_RANK,
    STRING_NAME_ENTRY_HEADER_NAME,
    STRING_NAME_ENTRY_HEADER_SCORE,
    STRING_NAME_ENTRY_HEADER_STAGE,
};

// The strings that show the route marks a high score stores.
static const struct {
    const char *mark;
    STRING text;
} m_Routes[] = {
    { SCORE_ROUTE_SHRINE, STRING_NAME_ENTRY_ROUTE_SHRINE },
    { SCORE_ROUTE_MAKAI, STRING_NAME_ENTRY_ROUTE_MAKAI },
    { SCORE_ROUTE_JIGOKU, STRING_NAME_ENTRY_ROUTE_JIGOKU },
    { SCORE_ROUTE_CLEAR, STRING_NAME_ENTRY_ROUTE_CLEAR },
    { SCORE_ROUTE_NONE, STRING_NAME_ENTRY_ROUTE_NONE },
};

static const char m_Digits[][M_LETTER_SIZE] = {
    "０", "１", "２", "３", "４", "５", "６", "７", "８", "９",
};

static void M_Utf8(const uint32_t code_point, char out[M_LETTER_SIZE])
{
    out[0] = (char)(0xe0 | (code_point >> 12));
    out[1] = (char)(0x80 | ((code_point >> 6) & 0x3f));
    out[2] = (char)(0x80 | (code_point & 0x3f));
    out[3] = '\0';
}

// Returns the text of a cell of the table, writing a letter's to letter.
static const char *M_Cell(
    const int32_t row, const int32_t column, char letter[M_LETTER_SIZE])
{
    if (row < 4) {
        const uint32_t first = row < 2 ? 0xff41u : 0xff21u;
        M_Utf8(first + (uint32_t)((row % 2) * 18 + column), letter);
        return letter;
    }
    if (row == 4) {
        return m_Symbols[column];
    }
    if (column < 10) {
        return m_Digits[column];
    }
    if (column == 10) {
        return g_Strings[STRING_NAME_ENTRY_SPACE];
    }
    if (column == 15 || column == 16) {
        return column == 15 ? "←" : "→";
    }
    return g_Strings[STRING_NAME_ENTRY_END];
}

static void M_TableText(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color, const DRAW_TEXT_WEIGHT weight, const bool reverse,
    const bool clear)
{
    const DRAW_TEXT_STYLE style = {
        .weight = weight,
        .reverse = reverse,
        .clear_background = clear,
    };
    Draw_Text(&m_Assets->font, text, left, top, color, &style);
}

// The style of the table's cells, which M_TableWidth measures.
static const DRAW_TEXT_STYLE m_Bold = { .weight = DRAW_TEXT_BOLD };

static int32_t M_TableWidth(const char *const text)
{
    return Draw_MeasureText(&m_Assets->font, text, &m_Bold);
}

// Returns the text that shows a stored name: the default name's string for
// the default name, which no entry can type, and the name itself otherwise.
static const char *M_NameText(const char *const name)
{
    return strcmp(name, SCORE_DEFAULT_NAME) == 0
        ? g_Strings[STRING_NAME_ENTRY_DEFAULT_NAME]
        : name;
}

static const char *M_RouteText(const char *const route)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Routes); i++) {
        if (strcmp(route, m_Routes[i].mark) == 0) {
            return g_Strings[m_Routes[i].text];
        }
    }
    return route;
}

static void M_EntryScore(
    const int32_t value, const int32_t digits, const int32_t left,
    const int32_t top, const uint8_t color, const DRAW_TEXT_WEIGHT weight)
{
    char full[96] = "";
    uint32_t divisor = 1;
    for (int32_t i = 1; i < digits; i++) {
        divisor *= 10;
    }
    bool put = false;
    for (int32_t i = 0; i < digits; i++) {
        const uint32_t digit = ((uint32_t)value / divisor) % 10;
        put |= digit != 0;
        strcat(full, put ? m_Digits[digit] : "　");
        divisor /= 10;
    }
    M_TableText(full, left, top, color, weight, false, false);
}

static void M_Alphabet(
    const int32_t row, const int32_t column, const bool selected)
{
    const int32_t left = 32 + column * 32;
    const int32_t top = 240 + row * 24;
    Video_RestoreRect16(left, top, 32, 16);
    char letter[M_LETTER_SIZE];
    const char *const text = M_Cell(row, column, letter);
    M_TableText(
        text, left, top, selected ? 3 : 7, DRAW_TEXT_BOLD, selected, false);
}

static void M_Name(void)
{
    const int32_t top = 64 + m_NameEntry.place * 16;
    Video_RestoreRect16(144, top, 128, 16);
    for (int32_t i = 0; i < 8; i++) {
        M_TableText(
            m_NameEntry.slots[i], 144 + i * 16, top, 3, DRAW_TEXT_BOLD, false,
            false);
    }
    M_TableText(
        "＿", 144 + m_NameEntry.cursor * 16, top, 3, DRAW_TEXT_NORMAL, false,
        false);
}

static void M_Initial(void)
{
    const bool gameover = m_NameEntry.context == NAME_ENTRY_GAMEOVER;
    Video_AccessPage(1);
    const int32_t title_top = gameover ? 384 : 0;
    const STRING difficulty = m_DifficultyLabels[m_NameEntry.difficulty];
    M_TableText(
        g_Strings[STRING_NAME_ENTRY_TITLE], 0, title_top, 7, DRAW_TEXT_BOLD,
        false, true);
    M_TableText(
        g_Strings[difficulty], 192, title_top, 7, DRAW_TEXT_BOLD, false, true);
    Video_AccessPage(0);
    Video_CopyDoubled(48, 0, 0, gameover ? 384 : 0, 288, 16);
    if (gameover) {
        Video_CopyRect(0, 0, 384, 288, 16, 1, 0, 384);
    }
    static const int32_t columns[] = { 32, 144, 352, 512 };
    for (int32_t i = 0; i < 4; i++) {
        M_TableText(
            g_Strings[m_Headers[i]], columns[i], 48, 3, DRAW_TEXT_BLACK, false,
            false);
    }
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const e =
            &g_HighScores->lists[m_NameEntry.difficulty].entries[i];
        const uint8_t color = i == m_NameEntry.place ? 3 : 7;
        const int32_t top = 64 + i * 16;
        M_TableText(
            g_Strings[m_Places[i]], 32, top, color, DRAW_TEXT_BOLD, false,
            false);
        M_TableText(
            i == m_NameEntry.place ? "＿＿＿＿＿＿＿＿" : M_NameText(e->name),
            144, top, color, DRAW_TEXT_BOLD, false, false);
        M_EntryScore(e->score, 7, 352, top, color, DRAW_TEXT_BLACK);
        // The dash follows the stage, two cells or a wider string, and the
        // route follows the dash.
        int32_t dash_left = 560;
        if (e->stage < 40) {
            M_EntryScore(e->stage, 2, 528, top, color, DRAW_TEXT_BOLD);
        } else if (
            e->stage == SCORE_STAGE_MAKAI_CLEAR
            || e->stage == SCORE_STAGE_JIGOKU_CLEAR) {
            const STRING route = e->stage == SCORE_STAGE_MAKAI_CLEAR
                ? STRING_NAME_ENTRY_STAGE_MAKAI
                : STRING_NAME_ENTRY_STAGE_JIGOKU;
            const char *const stage = g_Strings[route];
            M_TableText(stage, 528, top, color, DRAW_TEXT_BOLD, false, false);
            dash_left = MAX(dash_left, 528 + M_TableWidth(stage));
        }
        M_TableText("－", dash_left, top, color, DRAW_TEXT_BOLD, false, false);
        const int32_t route_left = dash_left + M_TableWidth("－");
        M_TableText(
            M_RouteText(e->route), route_left, top, color, DRAW_TEXT_BOLD,
            false, false);
    }
    Input_ClearGame();
    if (m_NameEntry.place == HIGH_SCORE_LIST_SIZE) {
        Input_HoldConfirm();
        m_NameEntry.phase = NAME_ENTRY_RELEASE;
        return;
    }
    for (int32_t row = 0; row < 6; row++) {
        for (int32_t col = 0; col < 18; col++) {
            if (((row == 1 || row == 3) && col >= 8)
                || (row == 5 && col > 10 && col < 15)) {
                continue;
            }
            M_Alphabet(row, col, row == 0 && col == 0);
        }
    }
    m_NameEntry.phase = NAME_ENTRY_ENTRY_INPUT;
}

// Ends the entry and syncs the session's high score leader; returns to Game
// Over, or after the ending begins the switch back to OP.
static void M_Finish(void)
{
    HighScores_SyncSession();
    if (m_NameEntry.context == NAME_ENTRY_ENDING) {
        BlackOut_Begin(&m_NameEntry.black_out);
        m_NameEntry.phase = NAME_ENTRY_SWITCH;
    } else {
        m_NameEntry.phase = NAME_ENTRY_DONE;
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static void M_Complete(void)
{
    HIGH_SCORE_LIST *const list =
        &HighScores_Edit()->lists[m_NameEntry.difficulty];
    HIGH_SCORE *const entry = &list->entries[m_NameEntry.place];
    entry->name[0] = '\0';
    for (int32_t i = 0; i < 8; i++) {
        strcat(entry->name, m_NameEntry.slots[i]);
    }
    Input_Consume(INPUT_PRESS_OK);
    HighScores_QueueSave(m_NameEntry.difficulty);
    M_Finish();
}

static bool M_Shot(const int32_t row, const int32_t column)
{
    const bool was_last = m_NameEntry.cursor == 7;
    if (row == 5 && column >= 15) {
        if (column == 17) {
            return true;
        }
        if (column == 15 && m_NameEntry.cursor > 0) {
            m_NameEntry.cursor--;
        } else if (column == 16 && m_NameEntry.cursor < 7) {
            m_NameEntry.cursor++;
        }
    } else {
        if (row == 5 && column == 10) {
            strcpy(m_NameEntry.slots[m_NameEntry.cursor], "　");
        } else {
            char letter[M_LETTER_SIZE];
            const char *const text = M_Cell(row, column, letter);
            strcpy(m_NameEntry.slots[m_NameEntry.cursor], text);
        }
        if (m_NameEntry.cursor < 7) {
            m_NameEntry.cursor++;
        }
    }
    const bool jump = was_last && m_NameEntry.context == NAME_ENTRY_GAMEOVER
        && !(row == 5 && column >= 15);
    M_Name();
    if (jump) {
        M_Alphabet(m_NameEntry.row, m_NameEntry.column, false);
        m_NameEntry.row = 5;
        m_NameEntry.column = 17;
        M_Alphabet(m_NameEntry.row, m_NameEntry.column, true);
    }
    return false;
}

bool NameEntry_OnInput(void)
{
    const int32_t old_row = m_NameEntry.row;
    const int32_t old_column = m_NameEntry.column;
    if (g_Input->up) {
        m_NameEntry.row = m_NameEntry.row == 0 ? 5 : m_NameEntry.row - 1;
        if ((m_NameEntry.row == 1 || m_NameEntry.row == 3)
            && m_NameEntry.column >= 8) {
            m_NameEntry.row--;
        }
        if (m_NameEntry.row == 5 && m_NameEntry.column > 10
            && m_NameEntry.column < 15) {
            m_NameEntry.row = 4;
        }
        Input_Consume(INPUT_PRESS_UP);
    } else if (g_Input->down) {
        m_NameEntry.row = m_NameEntry.row == 5 ? 0 : m_NameEntry.row + 1;
        if ((m_NameEntry.row == 1 || m_NameEntry.row == 3)
            && m_NameEntry.column >= 8) {
            m_NameEntry.row++;
        }
        if (m_NameEntry.row == 5 && m_NameEntry.column > 10
            && m_NameEntry.column < 15) {
            m_NameEntry.row = 0;
        }
        Input_Consume(INPUT_PRESS_DOWN);
    } else if (g_Input->horizontal == INPUT_LEFT) {
        m_NameEntry.column =
            m_NameEntry.column == 0 ? 17 : m_NameEntry.column - 1;
        if ((m_NameEntry.row == 1 || m_NameEntry.row == 3)
            && m_NameEntry.column >= 8) {
            m_NameEntry.column = 7;
        }
        if (m_NameEntry.row == 5 && m_NameEntry.column > 10
            && m_NameEntry.column < 15) {
            m_NameEntry.column = 10;
        }
        Input_Consume(INPUT_PRESS_HORIZONTAL);
    } else if (g_Input->horizontal == INPUT_RIGHT) {
        m_NameEntry.column =
            m_NameEntry.column == 17 ? 0 : m_NameEntry.column + 1;
        if ((m_NameEntry.row == 1 || m_NameEntry.row == 3)
            && m_NameEntry.column >= 8) {
            m_NameEntry.column = 0;
        }
        if (m_NameEntry.row == 5 && m_NameEntry.column > 10
            && m_NameEntry.column < 15) {
            m_NameEntry.column = 15;
        }
        Input_Consume(INPUT_PRESS_HORIZONTAL);
    } else if (g_Input->shot) {
        if (M_Shot(m_NameEntry.row, m_NameEntry.column)) {
            return true;
        }
        Input_Consume(INPUT_PRESS_SHOT);
        return false;
    } else if (g_Input->strike) {
        M_Shot(5, 15);
        Input_Consume(INPUT_PRESS_STRIKE);
        return false;
    } else {
        return false;
    }
    M_Alphabet(old_row, old_column, false);
    M_Alphabet(m_NameEntry.row, m_NameEntry.column, true);
    return false;
}

static void M_BeginEntry(
    const NAME_ENTRY_ASSETS *const assets, const NAME_ENTRY_CONTEXT context,
    const int32_t difficulty, const HIGH_SCORE *const entry)
{
    memset(&m_NameEntry, 0, sizeof(m_NameEntry));
    m_Assets = assets;
    m_NameEntry.context = context;
    m_NameEntry.difficulty = difficulty;
    HIGH_SCORE inserted = *entry;
    strcpy(inserted.name, "                ");
    HIGH_SCORE_LIST *const list = &HighScores_Edit()->lists[difficulty];
    m_NameEntry.place = Saves_InsertHighScore(list, &inserted);
    for (int32_t i = 0; i < 8; i++) {
        strcpy(m_NameEntry.slots[i], "  ");
    }
    Video_ShowPage(0);
    Video_SetScroll(0);
    if (context == NAME_ENTRY_ENDING) {
        M_Initial();
        return;
    }
    Video_AccessPage(0);
    Video_Clear();
    Colors_ShowSolid(0, 0, 0);
    const PI_IMAGE *const image = &assets->gameover;
    memcpy(g_Video->pages[1], image->pixels, VIDEO_PAGE_SIZE);
    memcpy(g_Video->pages[0], image->pixels, VIDEO_PAGE_SIZE);
    Colors_Init();
    COLORS saved;
    Colors_Import(&saved, image->palette);
    Colors_SetQuiet(&saved);
    Colors_BeginFade(&m_NameEntry.fade, COLORS_FADE_BLACK_IN);
    Wait_BeginEdge(&m_NameEntry.wait);
    m_NameEntry.phase = NAME_ENTRY_FADE_WAIT;
}

static void M_Update(void)
{
    const INPUT_SAMPLE *const raw = g_InputSample;
    while (true) {
        switch (m_NameEntry.phase) {
        case NAME_ENTRY_FADE_WAIT:
            if (!Wait_EdgeReady(&m_NameEntry.wait)) {
                return;
            }
            Colors_FadeStep(&m_NameEntry.fade);
            if (m_NameEntry.fade.remaining != 0) {
                Wait_BeginEdge(&m_NameEntry.wait);
                return;
            }
            M_Initial();
            break;
        case NAME_ENTRY_ENTRY_DELAY:
            const bool waiting = m_NameEntry.context == NAME_ENTRY_ENDING
                ? Wait_Frames() < 4
                : !Wait_DelayReady(4);
            if (waiting) {
                return;
            }
            m_NameEntry.inputs++;
            m_NameEntry.phase = NAME_ENTRY_ENTRY_INPUT;
            break;
        case NAME_ENTRY_ENTRY_INPUT: {
            if (m_NameEntry.context == NAME_ENTRY_ENDING) {
                Input_SenseEnding(raw);
            } else {
                Input_SenseGame(raw, false);
            }
            const bool action = g_Input->up || g_Input->down
                || g_Input->horizontal == INPUT_LEFT
                || g_Input->horizontal == INPUT_RIGHT || g_Input->shot
                || g_Input->strike;
            const bool enter = NameEntry_OnInput();
            if (enter || g_Input->ok
                || (m_NameEntry.context == NAME_ENTRY_GAMEOVER
                    && m_NameEntry.inputs > 1000)) {
                M_Complete();
                return;
            }
            if (!action) {
                return;
            }
            if (m_NameEntry.context == NAME_ENTRY_ENDING) {
                Wait_ResetFrame();
            }
            m_NameEntry.phase = NAME_ENTRY_ENTRY_DELAY;
            break;
        }
        case NAME_ENTRY_RELEASE:
            if (m_NameEntry.context == NAME_ENTRY_ENDING) {
                Input_SenseEnding(raw);
            } else {
                Input_SenseGame(raw, false);
            }
            if (!g_Input->ok || !g_Input->shot) {
                M_Finish();
                return;
            }
            return;
        case NAME_ENTRY_SWITCH:
            if (BlackOut_Tick(&m_NameEntry.black_out)) {
                Session_ClearHistory();
                Session_ClearProgress();
                Scene_Notify(SCENE_EVENT_RUN_OVER);
            }
            return;
        case NAME_ENTRY_DONE:
            return;
        }
    }
}

static void M_End(const SCENE next)
{
    memset(&m_NameEntry, 0, sizeof(m_NameEntry));
    m_Assets = nullptr;
}

static void M_BeginGameover(void)
{
    HIGH_SCORE entry = {
        .score = (int32_t)g_Session->score,
        .stage = (int16_t)(g_Session->stage_id + 1),
    };
    strcpy(
        entry.route,
        g_Session->stage_id < 5 //
            ? SCORE_ROUTE_SHRINE
            : g_Session->route == SESSION_ROUTE_MAKAI //
                ? SCORE_ROUTE_MAKAI
                : SCORE_ROUTE_JIGOKU);
    const int32_t difficulty = g_Session->settings.difficulty;
    M_BeginEntry(
        &g_Assets->name_entry, NAME_ENTRY_GAMEOVER, difficulty, &entry);
}

static void M_BeginEnding(void)
{
    const END_RESULT *const result = g_EndResult;
    const int16_t stage = result->route == SESSION_END_MAKAI
        ? SCORE_STAGE_MAKAI_CLEAR
        : SCORE_STAGE_JIGOKU_CLEAR;
    HIGH_SCORE entry = { .stage = stage, .route = SCORE_ROUTE_CLEAR };
    memcpy(&entry.score, &result->score, sizeof(entry.score));
    M_BeginEntry(
        &g_Assets->name_entry, NAME_ENTRY_ENDING, result->difficulty, &entry);
}

static RESULT M_Begin(const SCENE from)
{
    if (from == SCENE_ENDING) {
        M_BeginEnding();
    } else {
        M_BeginGameover();
    }
    return OK;
}

const SCENE_STRATEGY g_SceneNameEntry = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
