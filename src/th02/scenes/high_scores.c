#include "th02/scenes/high_scores.h"

#include "th02/assets/loaders/pictures.h"
#include "th02/assets/loaders/saves.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/assets/state.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/high_scores.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "pc98/zun/palette.h"
#include "shell/game.h"

#include <string.h>

typedef struct {
    int32_t score;
    uint8_t stage;
    uint8_t shot_type;
    int16_t year;
    uint8_t day;
    uint8_t month;
} HIGH_SCORES_RUN;

typedef enum {
    HIGH_SCORES_ENTRY_INPUT,
    HIGH_SCORES_ENTRY_FRAME,
    HIGH_SCORES_ENTRY_WAIT_KEY,
    HIGH_SCORES_ENTRY_COMPLETE,
} HIGH_SCORES_ENTRY_RESULT;

typedef struct {
    HIGH_SCORES_ENTRY_RESULT result;
    bool save_section;
} HIGH_SCORES_ENTRY_EVENTS;

typedef struct {
    uint16_t wait_frames;
    bool done;
} HIGH_SCORES_VIEW_EVENTS;

typedef enum {
    HIGH_SCORES_ENTRY_READ,
    HIGH_SCORES_ENTRY_TAIL,
    HIGH_SCORES_ENTRY_UNQUALIFIED,
    HIGH_SCORES_ENTRY_DONE,
} HIGH_SCORES_ENTRY_PHASE;

typedef struct {
    HIGH_SCORE_LIST *list;
    uint16_t keys;
    uint16_t input_locked;
    uint8_t input_delay;
    uint8_t col;
    uint8_t row;
    uint8_t name_pos;
    int8_t place;
    HIGH_SCORES_ENTRY_PHASE phase;
} HIGH_SCORES_ENTRY_MENU;

// Names what the name entry follows.
typedef enum {
    NAME_ENTRY_GAMEOVER,
    NAME_ENTRY_ENDING, // returns to the title
} NAME_ENTRY_CONTEXT;

typedef struct {
    HIGH_SCORES_ENTRY_EVENTS events;
    WAIT wait;
    NAME_ENTRY_CONTEXT context;
} HIGH_SCORES_ENTRY;

// clang-format off
static const uint8_t m_Alphabet[3][17] = {
    { 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5,
      0xb7, 0xb6, 0xb8, 0xb9, 0xba },
    { 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xc0, 0xc1, 0xc2, 0xc3, 0xda, 0xdb, 0xdc,
      0xdd, 0xde, 0xe0, 2, 3 },
    { 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xe1, 0xe2,
      0xe3, 0xe4, 0xe5, 0xe6, 0xe7 },
};
// clang-format on

static HIGH_SCORES_ENTRY_MENU m_Menu;
static HIGH_SCORES_ENTRY m_Entry;

typedef enum {
    HIGH_SCORES_VIEW_POLL,
    HIGH_SCORES_VIEW_FLIP,
    HIGH_SCORES_VIEW_EXIT,
    HIGH_SCORES_VIEW_HOLD,
    HIGH_SCORES_VIEW_DONE,
} HIGH_SCORES_VIEW_PHASE;

typedef struct {
    const HIGH_SCORES_ASSETS *assets;
    HIGH_SCORES_VIEW_PHASE phase;
    int16_t frame;
    uint16_t duration;
    uint8_t visible_page;
    bool input_allowed;
} HIGH_SCORES_VIEWER;

static HIGH_SCORES_VIEWER m_Viewer;

static const char m_Title[] = "HI SCORE";
static const char m_NameHeader[] = "NAME";
static const char m_Point[] = "POINT";
static const char m_Stage[] = "ST";

static void M_NameString(
    const HIGH_SCORE_LIST *const list, const int8_t place,
    const uint16_t attribute)
{
    const uint8_t *const name = list->entries[place].name_glyphs;
    ASSERT(memchr(name, 0, HIGH_SCORE_NAME_GLYPHS) != nullptr);
    Text_PutGaijiText(10, 6 + place, name, attribute);
}

static uint8_t M_Letter(const uint8_t col, const uint8_t row)
{
    ASSERT(col < 17 && row < 3);
    return m_Alphabet[row][col];
}

static void M_EntryAlphabet(
    const uint8_t col, const uint8_t row, const uint16_t attribute)
{
    Text_PutGaiji(10 + col * 2, 18 + row, M_Letter(col, row), attribute);
}

static void M_EntryTable(
    const HIGH_SCORE_LIST *const list, const bool ending, const int8_t place)
{
    ASSERT(place >= -1 && place < HIGH_SCORE_LIST_SIZE);
    Text_PutGaijiText(20, 2, Text_ToGaiji(m_Title).glyphs, TEXT_GREEN);
    Text_PutGaijiText(12, 4, Text_ToGaiji(m_NameHeader).glyphs, TEXT_GREEN);
    Text_PutGaijiText(27 + ending, 4, Text_ToGaiji(m_Point).glyphs, TEXT_GREEN);
    Text_PutGaijiText(41 + ending, 4, Text_ToGaiji(m_Stage).glyphs, TEXT_GREEN);
    if (place != -1) {
        for (uint8_t row = 0; row < 3; row++) {
            for (uint8_t col = 0; col < 17; col++) {
                M_EntryAlphabet(col, row, TEXT_WHITE);
            }
        }
        M_EntryAlphabet(0, 0, 0x85);
    }
    for (int8_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const uint16_t attribute = i == place ? TEXT_GREEN : TEXT_WHITE;
        const HIGH_SCORE *const entry = &list->entries[i];
        M_NameString(list, i, attribute);
        Text_PutNumber(26, 6 + i, 8, entry->score, attribute, false);
        Text_PutGaiji(
            44, 6 + i,
            entry->stage == STAGE_ENDING
                ? GAIJI_ALL
                : (uint8_t)(GAIJI_DIGIT_0 + entry->stage),
            attribute);
    }
    for (int8_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const uint16_t attribute = i == place ? TEXT_GREEN : TEXT_WHITE;
        if (i < HIGH_SCORE_LIST_SIZE - 1) {
            Text_PutGaiji(6, 6 + i, GAIJI_DIGIT_0 + 1 + i, attribute);
        } else {
            const uint16_t left = 5 - ending;
            Text_PutGaiji(left, 6 + i, GAIJI_DIGIT_0 + 1, attribute);
            Text_PutGaiji(left + 2, 6 + i, GAIJI_DIGIT_0, attribute);
        }
    }
}

static void M_EntryName(
    const HIGH_SCORE_LIST *const list, const int8_t place,
    const uint8_t position)
{
    ASSERT(place >= 0 && place < HIGH_SCORE_LIST_SIZE && position < 6);
    M_NameString(list, place, TEXT_GREEN);
    Text_PutGaiji(
        10 + position * 2, 6 + place,
        list->entries[place].name_glyphs[position], 0x85);
}

static const char m_ViewTitle[] = "HI SCORE";
static const char *const m_Difficulties[] = {
    " EASY  ",
    "NORMAL ",
    " HARD  ",
    "LUNATIC",
};

static void M_Glyph(
    const HIGH_SCORES_ASSETS *const assets, const uint16_t x, const uint16_t y,
    const uint8_t code)
{
    ASSERT(
        code >= HIGH_SCORES_DATE_FIRST
        && code < HIGH_SCORES_DATE_FIRST + HIGH_SCORES_DATE_GLYPHS);
    Text_PutGlyph(
        x, y, &assets->dates[code - HIGH_SCORES_DATE_FIRST], TEXT_WHITE);
}

static void M_Number(
    const HIGH_SCORES_ASSETS *const assets, const uint16_t x, const uint16_t y,
    const int16_t value, const uint16_t digits)
{
    int16_t divisor = digits == 4 ? 1000 : 10;
    for (uint16_t i = 0; i < digits; i++) {
        M_Glyph(assets, x + i, y, (uint8_t)('0' + value / divisor % 10));
        divisor /= 10;
    }
}

static void M_Table(
    const HIGH_SCORES *const high_scores, const SETTINGS *const settings,
    const HIGH_SCORES_ASSETS *const assets)
{
    const int32_t difficulty = settings->difficulty;
    ASSERT(difficulty >= DIFFICULTY_EASY && difficulty <= DIFFICULTY_LUNATIC);
    const HIGH_SCORE_LIST *const list = &high_scores->lists[difficulty];
    Text_PutGaijiText(22, 2, Text_ToGaiji(m_ViewTitle).glyphs, TEXT_GREEN);
    Text_PutGaijiText(
        40, 2, Text_ToGaiji(m_Difficulties[difficulty]).glyphs, TEXT_GREEN);
    Text_PutText(8, 4, &assets->header, UINT16_MAX, TEXT_GREEN);
    for (int16_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list->entries[i];
        ASSERT(
            memchr(entry->name_glyphs, 0, HIGH_SCORE_NAME_GLYPHS) != nullptr);
        ASSERT(entry->shot_type < SHOT_TYPE_COUNT);
        const uint16_t y = 7 + i;
        Text_PutGaijiText(12, y, entry->name_glyphs, TEXT_WHITE);
        Text_PutNumber(26, y, 8, entry->score, TEXT_WHITE, false);
        Text_PutGaiji(
            44, y,
            entry->stage == STAGE_ENDING //
                ? GAIJI_ALL
                : GAIJI_DIGIT_0 + entry->stage,
            TEXT_WHITE);
        Text_PutText(
            48, y, &assets->shot_types[entry->shot_type], UINT16_MAX,
            TEXT_WHITE);
        M_Number(assets, 56, y, entry->year, 4);
        M_Glyph(assets, 60, y, '/');
        M_Number(assets, 61, y, (int8_t)entry->month, 2);
        M_Glyph(assets, 63, y, '/');
        M_Number(assets, 64, y, (int8_t)entry->day, 2);
    }
    for (int16_t i = 0; i < HIGH_SCORE_LIST_SIZE - 1; i++) {
        Text_PutGaiji(9, 7 + i, GAIJI_DIGIT_0 + 1 + i, TEXT_WHITE);
    }
    Text_PutGaiji(8, 16, GAIJI_DIGIT_0 + 1, TEXT_WHITE);
    Text_PutGaiji(10, 16, GAIJI_DIGIT_0, TEXT_WHITE);
}

static void M_Fill(void)
{
    const CLIP *const clip = g_DrawClip;
    Draw_BoxFill(clip, clip->left, clip->top, clip->right, clip->bottom, 10);
}

static void M_ViewBegin(
    const HIGH_SCORES *const high_scores, const SETTINGS *const settings,
    const HIGH_SCORES_ASSETS *const assets)
{
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Video_Clear();
    Palette_Import(assets->palette);
    Palette_Show();
    Draw_ClipSetScoreTable();
    M_Fill();
    M_Table(high_scores, settings, assets);
    Video_AccessPage(0);
    Video_ShowPage(1);
}

static void M_ViewFrame(
    const HIGH_SCORES_ASSETS *const assets, const int16_t frame)
{
    M_Fill();
    for (int16_t offset = 0; offset <= 320; offset += 320) {
        for (int16_t i = 0; i < 4; i++) {
            int16_t x = (int16_t)(frame + 160 * i + offset);
            x %= 640;
            int16_t y = (int16_t)(100 * i - frame);
            while (y < 0) {
                y += 400;
            }
            Draw_SpriteRect(&assets->logo[0], x, y);
            Draw_SpriteRect(&assets->logo[1], x + 64, y);
        }
    }
}

static void M_ViewFlip(const uint8_t drawing_page, const uint8_t visible_page)
{
    Video_AccessPage(drawing_page);
    Video_ShowPage(visible_page);
}

static void M_ViewEnd(void)
{
    Draw_ClipReset();
}

static void M_Alphabet(const uint16_t attribute)
{
    M_EntryAlphabet(m_Menu.col, m_Menu.row, attribute);
}

static void M_Name(void)
{
    M_EntryName(m_Menu.list, m_Menu.place, m_Menu.name_pos);
}

static void M_Move(const bool vertical, const int direction)
{
    M_Alphabet(TEXT_WHITE);
    uint8_t *const coord = vertical ? &m_Menu.row : &m_Menu.col;
    const int maximum = vertical ? 2 : 16;
    const int next = *coord + direction;
    *coord = next < 0 ? maximum : next > maximum ? 0 : next;
    M_Alphabet(0x85);
}

static HIGH_SCORES_ENTRY_EVENTS M_Exit(void)
{
    m_Menu.phase = HIGH_SCORES_ENTRY_DONE;
    return (HIGH_SCORES_ENTRY_EVENTS) { HIGH_SCORES_ENTRY_COMPLETE, true };
}

int32_t HighScores_GetMainScore(
    const int32_t internal_score, const uint16_t continues)
{
    return (int32_t)((uint32_t)internal_score * 10u + continues);
}

static void M_MenuInit(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
}

static HIGH_SCORES_ENTRY_EVENTS M_MenuBegin(
    HIGH_SCORE_LIST *const list, const HIGH_SCORES_RUN *const run,
    const bool ending)
{
    M_MenuInit();
    m_Menu.list = list;
    m_Menu.place = -1;
    if (list->entries[HIGH_SCORE_LIST_SIZE - 1].score <= run->score) {
        int place = HIGH_SCORE_LIST_SIZE - 1;
        while (place > 0 && list->entries[place - 1].score <= run->score) {
            place--;
        }
        for (int shift = HIGH_SCORE_LIST_SIZE - 1; shift > place; shift--) {
            HIGH_SCORE *const dest = &list->entries[shift];
            const HIGH_SCORE *const src = &list->entries[shift - 1];
            dest->score = src->score;
            memcpy(
                dest->name_glyphs, src->name_glyphs,
                HIGH_SCORE_NAME_GLYPHS - 1);
            dest->stage = src->stage;
            dest->year = src->year;
            dest->month = src->month;
            dest->day = src->day;
            dest->shot_type = src->shot_type;
        }
        HIGH_SCORE *const entry = &list->entries[place];
        entry->score = run->score;
        entry->stage = run->stage;
        entry->year = run->year;
        entry->day = run->day;
        entry->month = run->month;
        entry->shot_type = run->shot_type;
        memset(entry->name_glyphs, 0xda, HIGH_SCORE_NAME_GLYPHS - 1);
        m_Menu.place = place;
    }
    M_EntryTable(list, ending, m_Menu.place);
    m_Menu.input_locked = 1;
    m_Menu.phase = m_Menu.place < 0 //
        ? HIGH_SCORES_ENTRY_UNQUALIFIED
        : HIGH_SCORES_ENTRY_READ;
    const HIGH_SCORES_ENTRY_RESULT result =
        m_Menu.place < 0 ? HIGH_SCORES_ENTRY_WAIT_KEY : HIGH_SCORES_ENTRY_INPUT;
    return (HIGH_SCORES_ENTRY_EVENTS) { result, false };
}

static HIGH_SCORES_ENTRY_EVENTS M_MenuStep(const uint16_t keys)
{
    if (m_Menu.phase == HIGH_SCORES_ENTRY_DONE) {
        return (HIGH_SCORES_ENTRY_EVENTS) { HIGH_SCORES_ENTRY_COMPLETE, false };
    }
    if (m_Menu.phase == HIGH_SCORES_ENTRY_UNQUALIFIED) {
        m_Menu.phase = HIGH_SCORES_ENTRY_DONE;
        return (HIGH_SCORES_ENTRY_EVENTS) { HIGH_SCORES_ENTRY_COMPLETE, false };
    }
    if (m_Menu.phase == HIGH_SCORES_ENTRY_TAIL) {
        m_Menu.input_locked = m_Menu.keys;
        if (m_Menu.input_locked != 0) {
            m_Menu.input_delay++;
            if (m_Menu.input_delay > 30 && (m_Menu.input_delay & 1) == 0) {
                m_Menu.input_locked = 0;
            }
        } else {
            m_Menu.input_delay = 0;
        }
        m_Menu.phase = HIGH_SCORES_ENTRY_READ;
        return (HIGH_SCORES_ENTRY_EVENTS) { HIGH_SCORES_ENTRY_INPUT, false };
    }
    ASSERT(m_Menu.row < 3 && m_Menu.col < 17 && m_Menu.name_pos < 6);
    m_Menu.keys = keys;
    if (m_Menu.input_locked == 0) {
        if ((keys & GAME_KEY_UP) != 0) {
            M_Move(true, -1);
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            M_Move(true, 1);
        }
        if ((keys & GAME_KEY_LEFT) != 0) {
            M_Move(false, -1);
        }
        if ((keys & GAME_KEY_RIGHT) != 0) {
            M_Move(false, 1);
        }
        uint8_t *const name = m_Menu.list->entries[m_Menu.place].name_glyphs;
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            if (m_Menu.row != 2 || m_Menu.col < 13) {
                name[m_Menu.name_pos] = M_Letter(m_Menu.col, m_Menu.row);
                if (m_Menu.name_pos == 5) {
                    M_Alphabet(TEXT_WHITE);
                    m_Menu.col = 16;
                    m_Menu.row = 2;
                    M_Alphabet(0x85);
                }
                if (m_Menu.name_pos < 5) {
                    m_Menu.name_pos++;
                }
            } else if (m_Menu.col == 13) {
                name[m_Menu.name_pos] = 0xcf;
                if (m_Menu.name_pos < 5) {
                    m_Menu.name_pos++;
                }
            } else if (m_Menu.col == 14) {
                if (m_Menu.name_pos > 0) {
                    m_Menu.name_pos--;
                }
                name[m_Menu.name_pos] = 0xcf;
            } else if (m_Menu.col == 15) {
                if (m_Menu.name_pos < 5) {
                    m_Menu.name_pos++;
                }
            } else {
                return M_Exit();
            }
            M_Name();
        }
        if ((keys & GAME_KEY_BOMB) != 0) {
            name[m_Menu.name_pos] = 0xcf;
            if (m_Menu.name_pos > 0) {
                m_Menu.name_pos--;
            }
            M_Name();
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            return M_Exit();
        }
    }
    m_Menu.phase = HIGH_SCORES_ENTRY_TAIL;
    return (HIGH_SCORES_ENTRY_EVENTS) { HIGH_SCORES_ENTRY_FRAME, false };
}

static HIGH_SCORES_ENTRY_EVENTS M_Complete(void)
{
    const HIGH_SCORES_ENTRY_EVENTS events = m_Entry.events;
    m_Entry.events.save_section = false;
    return events;
}

// Starts the name entry for a run's score and date; a score that does not
// qualify only waits for release and press.
static void M_BeginEntry(
    HIGH_SCORE_LIST *const list, const HIGH_SCORES_RUN *const run,
    const NAME_ENTRY_CONTEXT context, const INPUT_SAMPLE *const input)
{
    memset(&m_Entry, 0, sizeof(m_Entry));
    m_Entry.context = context;
    M_MenuInit();
    Hud_WipePlayfield();
    const bool ending = context == NAME_ENTRY_ENDING;
    m_Entry.events = M_MenuBegin(list, run, ending);
    if (m_Entry.events.result == HIGH_SCORES_ENTRY_WAIT_KEY) {
        Wait_Key(&m_Entry.wait, Input_HasWaitKey(input));
    }
}

// Runs one frame; a completed entry requests save_section once.
static HIGH_SCORES_ENTRY_EVENTS M_UpdateEntry(const INPUT_SAMPLE *const input)
{
    while (true) {
        switch (m_Entry.events.result) {
        case HIGH_SCORES_ENTRY_INPUT:
            m_Entry.events = M_MenuStep(Input_Sense(input));
            if (m_Entry.events.result == HIGH_SCORES_ENTRY_COMPLETE) {
                return M_Complete();
            }
            Wait_Delay(&m_Entry.wait, 1);
            return m_Entry.events;
        case HIGH_SCORES_ENTRY_FRAME:
            if (!Wait_Ready(&m_Entry.wait)) {
                return m_Entry.events;
            }
            m_Entry.events = M_MenuStep(0);
            break;
        case HIGH_SCORES_ENTRY_WAIT_KEY:
            if (Wait_KeyReady(&m_Entry.wait, Input_HasWaitKey(input))) {
                m_Entry.events = M_MenuStep(0);
                return M_Complete();
            }
            return m_Entry.events;
        case HIGH_SCORES_ENTRY_COMPLETE:
            return M_Complete();
        }
    }
}

// Shows the scores for duration+1 frames and a 20-frame hold.
static void M_BeginView(
    const HIGH_SCORES *const high_scores, const SETTINGS *const settings,
    const HIGH_SCORES_ASSETS *const assets, const uint16_t duration)
{
    ASSERT(duration <= 32766);
    memset(&m_Viewer, 0, sizeof(m_Viewer));
    m_Viewer.assets = assets;
    m_Viewer.duration = duration;
    m_Viewer.visible_page = 1;
    M_ViewBegin(high_scores, settings, assets);
}

// Runs one frame; after a clear poll, the next nonzero mask exits.
static HIGH_SCORES_VIEW_EVENTS M_UpdateView(const uint16_t keys)
{
    if (m_Viewer.phase == HIGH_SCORES_VIEW_DONE) {
        return (HIGH_SCORES_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == HIGH_SCORES_VIEW_HOLD) {
        M_ViewEnd();
        m_Viewer.phase = HIGH_SCORES_VIEW_DONE;
        return (HIGH_SCORES_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == HIGH_SCORES_VIEW_FLIP) {
        const uint8_t drawing_page = m_Viewer.visible_page;
        m_Viewer.visible_page ^= 1;
        M_ViewFlip(drawing_page, m_Viewer.visible_page);
        m_Viewer.phase = m_Viewer.frame > m_Viewer.duration
            ? HIGH_SCORES_VIEW_EXIT
            : HIGH_SCORES_VIEW_POLL;
    }
    if (m_Viewer.phase == HIGH_SCORES_VIEW_POLL) {
        if (!m_Viewer.input_allowed && keys == 0) {
            m_Viewer.input_allowed = true;
        } else if (m_Viewer.input_allowed && keys != 0) {
            m_Viewer.phase = HIGH_SCORES_VIEW_EXIT;
        }
        if (m_Viewer.phase == HIGH_SCORES_VIEW_POLL) {
            m_Viewer.frame++;
            M_ViewFrame(m_Viewer.assets, m_Viewer.frame);
            m_Viewer.phase = HIGH_SCORES_VIEW_FLIP;
            return (HIGH_SCORES_VIEW_EVENTS) { .wait_frames = 1 };
        }
    }
    m_Viewer.phase = HIGH_SCORES_VIEW_HOLD;
    return (HIGH_SCORES_VIEW_EVENTS) { .wait_frames = 20 };
}

// Holds the browse's frame wait.
static WAIT m_BrowseWait;

static void M_EntryUpdate(void)
{
    const HIGH_SCORES_ENTRY_EVENTS events = M_UpdateEntry(g_InputSample);
    if (events.save_section) {
        HighScores_QueueSave();
    }
    if (events.result == HIGH_SCORES_ENTRY_COMPLETE) {
        const bool ending = m_Entry.context == NAME_ENTRY_ENDING;
        Scene_Notify(ending ? SCENE_EVENT_DONE : SCENE_EVENT_CONTINUE_PROMPT);
    }
}

static RESULT M_EntryBegin(const SCENE from)
{
    const SESSION *const session = g_Session;
    const NAME_ENTRY_CONTEXT context =
        from == SCENE_ENDING ? NAME_ENTRY_ENDING : NAME_ENTRY_GAMEOVER;
    if (context == NAME_ENTRY_GAMEOVER) {
        Score_Set(session->score);
    }
    Palette_SetTone(50);
    const uint32_t date =
        g_InputSample->date != 0 ? g_InputSample->date : 19000101;
    const bool ending = context == NAME_ENTRY_ENDING;
    const uint8_t stage = ending ? STAGE_ENDING : (uint8_t)(session->stage + 1);
    const HIGH_SCORES_RUN run = {
        .score = session->score,
        .stage = stage,
        .shot_type = session->shot_type,
        .year = (int16_t)(date / 10000),
        .day = (uint8_t)(date % 100),
        .month = (uint8_t)(date / 100 % 100),
    };
    HIGH_SCORE_LIST *const list =
        &HighScores_Edit()->lists[session->difficulty];
    M_BeginEntry(list, &run, context, g_InputSample);
    M_EntryUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_EntryBegin,
    .update = M_EntryUpdate,
};

static void M_BrowseStep(void)
{
    const HIGH_SCORES_VIEW_EVENTS events =
        M_UpdateView(Input_Sense(g_InputSample));
    if (events.done) {
        Scene_Notify(SCENE_EVENT_DONE);
    } else {
        Wait_Delay(&m_BrowseWait, events.wait_frames);
    }
}

static RESULT M_BrowseBegin(const SCENE from)
{
    memset(&m_BrowseWait, 0, sizeof(m_BrowseWait));
    const bool demo = from == SCENE_OPENING;
    if (demo) {
        Palette_SetTone(100);
    }
    M_BeginView(g_HighScores, g_Settings, &g_Assets->scores, demo ? 350 : 2000);
    M_BrowseStep();
    return OK;
}

static void M_BrowseUpdate(void)
{
    if (Wait_Ready(&m_BrowseWait)) {
        Wait_Cancel(&m_BrowseWait);
        M_BrowseStep();
    }
}

// Loads the high scores once for both scenes.
static RESULT M_BrowseInit(void)
{
    return HighScores_Load();
}

const SCENE_STRATEGY g_SceneScoreBrowse = {
    .init = M_BrowseInit,
    .begin = M_BrowseBegin,
    .update = M_BrowseUpdate,
};
