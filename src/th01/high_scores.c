#include "th01/high_scores.h"

#include "th01/assets/loaders/fonts.h"
#include "th01/display/draw.h"
#include "th01/display/video.h"
#include "th01/session.h"

#include "core/base/log.h"

#include <string.h>

typedef enum {
    HIGH_SCORES_FADE_WAIT,
    HIGH_SCORES_ENTRY_INPUT,
    HIGH_SCORES_ENTRY_DELAY,
    HIGH_SCORES_RELEASE,
    HIGH_SCORES_DONE,
} HIGH_SCORES_PHASE;

typedef struct {
    PALETTE_FADE fade;
    VSYNC_WAIT wait;
    HIGH_SCORES_CONTEXT context;
    HIGH_SCORES_PHASE phase;
    int32_t difficulty;
    int32_t place;
    int32_t row;
    int32_t column;
    int32_t cursor;
    int32_t inputs;
    char slots[8][9];
} HIGH_SCORES_ENTRY;

static HIGH_SCORES m_HighScores;
static HIGH_SCORES_ENTRY m_Registration;

static const HIGH_SCORES_ASSETS *m_Assets;

static const char *const m_DifficultyLabels[] = {
    "　イージー　",
    "　ノーマル　",
    "　ハード　　",
    "ルナティック",
};

static const char *const m_Places[] = {
    "　靈　神　", "太元帥明王", "　天　仙　", "　神　仙　", "　地　仙　",
    "　人　仙　", "　仙　女　", "陰　陽　師", "靈　媒　師", "修　業　者",
};

static const char *const m_Symbols[] = {
    "！", "？", "＃", "＆", "＊", "§", "☆",  "◆",  "∞",
    "∴",  "♂",  "♀",  "…",  "“",  "”", "／", "．", "・",
};

static const char *const m_Headers[] = {
    "　霊　位　",
    "　　名　　前　　",
    "　　得　　点　　",
    "ステージ・ルート",
};

static const char m_Title[] = "東方靈異伝　強者の記録　";
static const char m_Digits[][4] = {
    "０", "１", "２", "３", "４", "５", "６", "７", "８", "９",
};

static void M_Utf8(const uint32_t code_point, char out[9])
{
    out[0] = (char)(0xe0 | (code_point >> 12));
    out[1] = (char)(0x80 | ((code_point >> 6) & 0x3f));
    out[2] = (char)(0x80 | (code_point & 0x3f));
    out[3] = '\0';
}

static void M_Cell(const int32_t row, const int32_t column, char out[9])
{
    if (row < 4) {
        M_Utf8(
            (row < 2 ? 0xff41u : 0xff21u) + (uint32_t)((row % 2) * 18 + column),
            out);
    } else if (row == 4) {
        strcpy(out, m_Symbols[column]);
    } else if (column < 10) {
        strcpy(out, m_Digits[column]);
    } else {
        strcpy(
            out,
            column == 10 //
                ? "SP"
                : column == 15 //
                    ? "←"
                    : column == 16 //
                        ? "→"
                        : "終");
    }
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
    Video_RestoreRect16((GFX_RECT) { left, top, 32, 16 });
    char text[9];
    M_Cell(row, column, text);
    M_TableText(
        text, left, top, selected ? 3 : 7, DRAW_TEXT_BOLD, selected, false);
}

static void M_Name(void)
{
    const int32_t top = 64 + m_Registration.place * 16;
    Video_RestoreRect16((GFX_RECT) { 144, top, 128, 16 });
    for (int32_t i = 0; i < 8; i++) {
        M_TableText(
            m_Registration.slots[i], 144 + i * 16, top, 3, DRAW_TEXT_BOLD,
            false, false);
    }
    M_TableText(
        "＿", 144 + m_Registration.cursor * 16, top, 3, DRAW_TEXT_NORMAL, false,
        false);
}

static void M_Initial(void)
{
    const bool gameover = m_Registration.context == HIGH_SCORES_GAMEOVER;
    Video_SelectDrawingPage(1);
    M_TableText(m_Title, 0, gameover ? 384 : 0, 7, DRAW_TEXT_BOLD, false, true);
    M_TableText(
        m_DifficultyLabels[m_Registration.difficulty], 192, gameover ? 384 : 0,
        7, DRAW_TEXT_BOLD, false, true);
    Video_SelectDrawingPage(0);
    Video_CopyDoubled(48, 0, 0, gameover ? 384 : 0, 288, 16);
    if (gameover) {
        Video_CopyRect(0, (GFX_RECT) { 0, 384, 288, 16 }, 1, 0, 384);
    }
    static const int32_t columns[] = { 32, 144, 352, 512 };
    for (int32_t i = 0; i < 4; i++) {
        M_TableText(
            m_Headers[i], columns[i], 48, 3, DRAW_TEXT_BLACK, false, false);
    }
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const e =
            &m_HighScores.lists[m_Registration.difficulty].entries[i];
        const uint8_t color = i == m_Registration.place ? 3 : 7;
        const int32_t top = 64 + i * 16;
        M_TableText(m_Places[i], 32, top, color, DRAW_TEXT_BOLD, false, false);
        M_TableText(
            i == m_Registration.place ? "＿＿＿＿＿＿＿＿" : e->name, 144, top,
            color, DRAW_TEXT_BOLD, false, false);
        M_EntryScore(e->score, 7, 352, top, color, DRAW_TEXT_BLACK);
        if (e->stage < 40) {
            M_EntryScore(e->stage, 2, 528, top, color, DRAW_TEXT_BOLD);
        } else if (
            e->stage == SCORE_STAGE_MAKAI_CLEAR
            || e->stage == SCORE_STAGE_JIGOKU_CLEAR) {
            M_TableText(
                e->stage == SCORE_STAGE_MAKAI_CLEAR ? "魔界" : "地獄", 528, top,
                color, DRAW_TEXT_BOLD, false, false);
        }
        M_TableText("－", 560, top, color, DRAW_TEXT_BOLD, false, false);
        M_TableText(e->route, 576, top, color, DRAW_TEXT_BOLD, false, false);
    }
    Input_ResetGame();
    if (m_Registration.place == HIGH_SCORE_LIST_SIZE) {
        Input_HoldConfirm();
        m_Registration.phase = HIGH_SCORES_RELEASE;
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
    m_Registration.phase = HIGH_SCORES_ENTRY_INPUT;
}

static void M_Complete(void)
{
    HIGH_SCORE *const entry = &m_HighScores.lists[m_Registration.difficulty]
                                   .entries[m_Registration.place];
    entry->name[0] = '\0';
    for (int32_t i = 0; i < 8; i++) {
        strcat(entry->name, m_Registration.slots[i]);
    }
    Input_Consume(GAME_INPUT_PRESS_OK);
    Saves_QueueHighScores(&m_HighScores, m_Registration.difficulty);
    m_Registration.phase = HIGH_SCORES_DONE;
}

static bool M_Shot(const int32_t row, const int32_t column)
{
    const bool was_last = m_Registration.cursor == 7;
    if (row == 5 && column >= 15) {
        if (column == 17) {
            return true;
        }
        if (column == 15 && m_Registration.cursor > 0) {
            m_Registration.cursor--;
        } else if (column == 16 && m_Registration.cursor < 7) {
            m_Registration.cursor++;
        }
    } else {
        if (row == 5 && column == 10) {
            strcpy(m_Registration.slots[m_Registration.cursor], "　");
        } else {
            M_Cell(row, column, m_Registration.slots[m_Registration.cursor]);
        }
        if (m_Registration.cursor < 7) {
            m_Registration.cursor++;
        }
    }
    const bool jump = was_last && m_Registration.context == HIGH_SCORES_GAMEOVER
        && !(row == 5 && column >= 15);
    M_Name();
    if (jump) {
        M_Alphabet(m_Registration.row, m_Registration.column, false);
        m_Registration.row = 5;
        m_Registration.column = 17;
        M_Alphabet(m_Registration.row, m_Registration.column, true);
    }
    return false;
}

RESULT HighScores_LoadAssets(
    VFS *const vfs, VFS *const user_files, const FONT_ROM *const rom,
    const ALLOCATOR *const allocator, HIGH_SCORES_ASSETS *const out)
{
    Result_Log(
        Saves_LoadHighScores(vfs, user_files, &m_HighScores),
        LOG_LEVEL_WARNING);
    *out = (HIGH_SCORES_ASSETS) {};
    READER reader;
    MUST(Vfs_Open(vfs, "GAME_O.GRP", VFS_IN_MEMORY, &reader));
    const RESULT image = Pi_Load(&reader, allocator, &out->gameover);
    Reader_Close(&reader);
    MUST(image);
    FAIL_IF(
        out->gameover.width != VIDEO_WIDTH
            || out->gameover.height != VIDEO_HEIGHT,
        "GAME_O.GRP must be a 640 by 400 image");
    char code_points[8192] =
        "東方靈異伝　強者の記録イージーノーマルハードルナティック"
        "霊位名前得点ステージ・ルート靈神太元帥明王天仙地人女陰陽師媒修業者"
        "＿＿＿＿＿＿＿＿魔界地獄－社無完 "
        "ａｂｃｄｅｆｇｈｉｊｋｌｍｎｏｐｑｒｓｔｕｖｗｘｙｚ"
        "ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰＱＲＳＴＵＶＷＸＹＺ"
        "０１２３４５６７８９！？＃＆＊§☆◆∞∴♂♀…“”／．・SP←→終";
    for (int32_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
            strcat(code_points, m_HighScores.lists[difficulty].entries[i].name);
            strcat(
                code_points, m_HighScores.lists[difficulty].entries[i].route);
        }
    }
    return Fonts_LoadText(rom, code_points, allocator, &out->font);
}

bool HighScores_OnInput(void)
{
    const int32_t old_row = m_Registration.row,
                  old_column = m_Registration.column;
    if (g_Input->up) {
        m_Registration.row =
            m_Registration.row == 0 ? 5 : m_Registration.row - 1;
        if ((m_Registration.row == 1 || m_Registration.row == 3)
            && m_Registration.column >= 8) {
            m_Registration.row--;
        }
        if (m_Registration.row == 5 && m_Registration.column > 10
            && m_Registration.column < 15) {
            m_Registration.row = 4;
        }
        Input_Consume(GAME_INPUT_PRESS_UP);
    } else if (g_Input->down) {
        m_Registration.row =
            m_Registration.row == 5 ? 0 : m_Registration.row + 1;
        if ((m_Registration.row == 1 || m_Registration.row == 3)
            && m_Registration.column >= 8) {
            m_Registration.row++;
        }
        if (m_Registration.row == 5 && m_Registration.column > 10
            && m_Registration.column < 15) {
            m_Registration.row = 0;
        }
        Input_Consume(GAME_INPUT_PRESS_DOWN);
    } else if (g_Input->horizontal == GAME_INPUT_LEFT) {
        m_Registration.column =
            m_Registration.column == 0 ? 17 : m_Registration.column - 1;
        if ((m_Registration.row == 1 || m_Registration.row == 3)
            && m_Registration.column >= 8) {
            m_Registration.column = 7;
        }
        if (m_Registration.row == 5 && m_Registration.column > 10
            && m_Registration.column < 15) {
            m_Registration.column = 10;
        }
        Input_Consume(GAME_INPUT_PRESS_HORIZONTAL);
    } else if (g_Input->horizontal == GAME_INPUT_RIGHT) {
        m_Registration.column =
            m_Registration.column == 17 ? 0 : m_Registration.column + 1;
        if ((m_Registration.row == 1 || m_Registration.row == 3)
            && m_Registration.column >= 8) {
            m_Registration.column = 0;
        }
        if (m_Registration.row == 5 && m_Registration.column > 10
            && m_Registration.column < 15) {
            m_Registration.column = 15;
        }
        Input_Consume(GAME_INPUT_PRESS_HORIZONTAL);
    } else if (g_Input->shot) {
        if (M_Shot(m_Registration.row, m_Registration.column)) {
            return true;
        }
        Input_Consume(GAME_INPUT_PRESS_SHOT);
        return false;
    } else if (g_Input->strike) {
        M_Shot(5, 15);
        Input_Consume(GAME_INPUT_PRESS_STRIKE);
        return false;
    } else {
        return false;
    }
    M_Alphabet(old_row, old_column, false);
    M_Alphabet(m_Registration.row, m_Registration.column, true);
    return false;
}

void HighScores_Begin(
    const HIGH_SCORES_ASSETS *const assets, const HIGH_SCORES_CONTEXT context,
    const int32_t difficulty, const HIGH_SCORE *const entry)
{
    memset(&m_Registration, 0, sizeof(m_Registration));
    m_Assets = assets;
    m_Registration.context = context;
    m_Registration.difficulty = difficulty;
    HIGH_SCORE inserted = *entry;
    strcpy(inserted.name, "                ");
    m_Registration.place =
        Saves_InsertHighScore(&m_HighScores.lists[difficulty], &inserted);
    for (int32_t i = 0; i < 8; i++) {
        strcpy(m_Registration.slots[i], "  ");
    }
    Video_SelectVisiblePage(0);
    Video_SetScroll(0);
    if (context == HIGH_SCORES_ENDING) {
        M_Initial();
        return;
    }
    Video_SelectDrawingPage(0);
    Video_Clear();
    Palette_ShowSolid(0, 0, 0);
    const PI_IMAGE *const image = &assets->gameover;
    memcpy(g_Video->pages[1], image->pixels, VIDEO_PAGE_SIZE);
    memcpy(g_Video->pages[0], image->pixels, VIDEO_PAGE_SIZE);
    Palette_Init();
    PALETTE saved;
    Palette_Import(&saved, image->palette);
    Palette_SetQuiet(&saved);
    Palette_BeginFade(&m_Registration.fade, PALETTE_FADE_BLACK_IN);
    Wait_BeginEdge(&m_Registration.wait);
    m_Registration.phase = HIGH_SCORES_FADE_WAIT;
}

bool HighScores_Tick(const INPUT_SAMPLE *const raw)
{
    while (true) {
        switch (m_Registration.phase) {
        case HIGH_SCORES_FADE_WAIT:
            if (!Wait_EdgeReady(&m_Registration.wait)) {
                return false;
            }
            Palette_FadeStep(&m_Registration.fade);
            if (m_Registration.fade.remaining != 0) {
                Wait_BeginEdge(&m_Registration.wait);
                return false;
            }
            M_Initial();
            break;
        case HIGH_SCORES_ENTRY_DELAY:
            const bool waiting = m_Registration.context == HIGH_SCORES_ENDING
                ? g_WaitVSync->count1 < 4
                : !Wait_DelayReady(4);
            if (waiting) {
                return false;
            }
            m_Registration.inputs++;
            m_Registration.phase = HIGH_SCORES_ENTRY_INPUT;
            break;
        case HIGH_SCORES_ENTRY_INPUT: {
            if (m_Registration.context == HIGH_SCORES_ENDING) {
                Input_SenseEnding(raw);
            } else {
                Input_SenseGame(raw, false);
            }
            const bool action = g_Input->up || g_Input->down
                || g_Input->horizontal == GAME_INPUT_LEFT
                || g_Input->horizontal == GAME_INPUT_RIGHT || g_Input->shot
                || g_Input->strike;
            const bool enter = HighScores_OnInput();
            if (enter || g_Input->ok
                || (m_Registration.context == HIGH_SCORES_GAMEOVER
                    && m_Registration.inputs > 1000)) {
                M_Complete();
                return true;
            }
            if (!action) {
                return false;
            }
            if (m_Registration.context == HIGH_SCORES_ENDING) {
                Wait_ResetFrame();
            }
            m_Registration.phase = HIGH_SCORES_ENTRY_DELAY;
            break;
        }
        case HIGH_SCORES_RELEASE:
            if (m_Registration.context == HIGH_SCORES_ENDING) {
                Input_SenseEnding(raw);
            } else {
                Input_SenseGame(raw, false);
            }
            if (!g_Input->ok || !g_Input->shot) {
                m_Registration.phase = HIGH_SCORES_DONE;
                return true;
            }
            return false;
        case HIGH_SCORES_DONE:
            return true;
        }
    }
}

void HighScores_End(void)
{
    memset(&m_Registration, 0, sizeof(m_Registration));
    m_Assets = nullptr;
}

void HighScores_SyncSession(void)
{
    Session_SetTableHighScore(
        (uint32_t)m_HighScores.lists[g_Session->settings.difficulty]
            .entries[0]
            .score);
}

RESULT HighScores_FlushSaves(void)
{
    return Saves_SaveHighScores(&m_HighScores);
}
