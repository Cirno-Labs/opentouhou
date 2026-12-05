#include "th02/scenes/scores.h"

#include "th02/assets/loaders/pictures.h"
#include "th02/assets/loaders/saves.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/assets/state.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/title.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "shell/game/files.h"

#include <string.h>

typedef struct {
    int32_t score;
    uint8_t stage;
    uint8_t shot_type;
    int16_t year;
    uint8_t day;
    uint8_t month;
} SCORES_RUN;

typedef enum {
    SCORES_ENTRY_INPUT,
    SCORES_ENTRY_FRAME,
    SCORES_ENTRY_WAIT_KEY,
    SCORES_ENTRY_COMPLETE,
} SCORES_ENTRY_RESULT;

typedef struct {
    SCORES_ENTRY_RESULT result;
    bool save_section;
} SCORES_ENTRY_EVENTS;

typedef struct {
    uint16_t wait_frames;
    bool done;
} SCORES_VIEW_EVENTS;

typedef enum {
    SCORES_ENTRY_READ,
    SCORES_ENTRY_TAIL,
    SCORES_ENTRY_UNQUALIFIED,
    SCORES_ENTRY_DONE,
} SCORES_ENTRY_PHASE;

typedef struct {
    HIGH_SCORE_SECTION *section;
    uint16_t keys;
    uint16_t input_locked;
    uint8_t input_delay;
    uint8_t col;
    uint8_t row;
    uint8_t name_pos;
    int8_t place;
    SCORES_ENTRY_PHASE phase;
} SCORES_ENTRY_MENU;

typedef struct {
    SCORES_ENTRY_EVENTS events;
    WAIT wait;
} SCORES_ENTRY;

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

static SCORES_ENTRY_MENU m_Menu;
static SCORES_ENTRY m_Entry;

typedef enum {
    SCORES_VIEW_POLL,
    SCORES_VIEW_FLIP,
    SCORES_VIEW_EXIT,
    SCORES_VIEW_HOLD,
    SCORES_VIEW_DONE,
} SCORES_VIEW_PHASE;

typedef struct {
    const SCORES_ASSETS *assets;
    SCORES_VIEW_PHASE phase;
    int16_t frame;
    uint16_t duration;
    uint8_t visible_page;
    bool input_allowed;
} SCORES_VIEWER;

static SCORES_VIEWER m_Viewer;
static HIGH_SCORES m_Scores;
// The high scores changed since they were last written.
static bool m_SavePending;

const HIGH_SCORES *const g_Scores = &m_Scores;

static const char m_Title[] = "HI SCORE";
static const char m_NameHeader[] = "NAME";
static const char m_Point[] = "POINT";
static const char m_Stage[] = "ST";

static void M_NameString(
    const HIGH_SCORE_SECTION *const section, const int8_t place,
    const uint16_t attribute)
{
    const uint8_t *const name = section->records[place].name_glyphs;
    ASSERT(memchr(name, 0, HIGH_SCORES_NAME_GLYPHS) != nullptr);
    Text_PutGaijiString(10, 6 + place, name, attribute);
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
    const HIGH_SCORE_SECTION *const section, const bool ending,
    const int8_t place)
{
    ASSERT(place >= -1 && place < HIGH_SCORES_PLACES);
    Text_PutGaijiString(20, 2, Text_ToGaiji(m_Title).glyphs, TRAM_GREEN);
    Text_PutGaijiString(12, 4, Text_ToGaiji(m_NameHeader).glyphs, TRAM_GREEN);
    Text_PutGaijiString(
        27 + ending, 4, Text_ToGaiji(m_Point).glyphs, TRAM_GREEN);
    Text_PutGaijiString(
        41 + ending, 4, Text_ToGaiji(m_Stage).glyphs, TRAM_GREEN);
    if (place != -1) {
        for (uint8_t row = 0; row < 3; row++) {
            for (uint8_t col = 0; col < 17; col++) {
                M_EntryAlphabet(col, row, TRAM_WHITE);
            }
        }
        M_EntryAlphabet(0, 0, 0x85);
    }
    for (int8_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        const uint16_t attribute = i == place ? TRAM_GREEN : TRAM_WHITE;
        const HIGH_SCORE_RECORD *const record = &section->records[i];
        M_NameString(section, i, attribute);
        Text_PutNumber(26, 6 + i, 8, record->score, attribute, false);
        Text_PutGaiji(
            44, 6 + i,
            record->stage == STAGE_ENDING
                ? GAIJI_ALL
                : (uint8_t)(GAIJI_DIGIT_0 + record->stage),
            attribute);
    }
    for (int8_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        const uint16_t attribute = i == place ? TRAM_GREEN : TRAM_WHITE;
        if (i < HIGH_SCORES_PLACES - 1) {
            Text_PutGaiji(6, 6 + i, GAIJI_DIGIT_0 + 1 + i, attribute);
        } else {
            const uint16_t left = 5 - ending;
            Text_PutGaiji(left, 6 + i, GAIJI_DIGIT_0 + 1, attribute);
            Text_PutGaiji(left + 2, 6 + i, GAIJI_DIGIT_0, attribute);
        }
    }
}

static void M_EntryName(
    const HIGH_SCORE_SECTION *const section, const int8_t place,
    const uint8_t position)
{
    ASSERT(place >= 0 && place < HIGH_SCORES_PLACES && position < 6);
    M_NameString(section, place, TRAM_GREEN);
    Text_PutGaiji(
        10 + position * 2, 6 + place,
        section->records[place].name_glyphs[position], 0x85);
}

static const char m_ViewTitle[] = "HI SCORE";
static const char *const m_Ranks[] = {
    " EASY  ",
    "NORMAL ",
    " HARD  ",
    "LUNATIC",
};

static void M_Character(const uint16_t x, const uint16_t y, const uint8_t code)
{
    const TEXT_CHARACTER character = { .code = code };
    Text_PutCharacter(x, y, &character, TRAM_WHITE);
}

static void M_Number(
    const uint16_t x, const uint16_t y, const int16_t value,
    const uint16_t digits)
{
    int16_t divisor = digits == 4 ? 1000 : 10;
    for (uint16_t i = 0; i < digits; i++) {
        M_Character(x + i, y, (uint8_t)('0' + value / divisor % 10));
        divisor /= 10;
    }
}

static void M_Table(
    const HIGH_SCORES *const scores, const SETTINGS *const settings,
    const SCORES_ASSETS *const assets)
{
    const int32_t rank = settings->difficulty;
    ASSERT(rank >= DIFFICULTY_EASY && rank <= DIFFICULTY_LUNATIC);
    const HIGH_SCORE_SECTION *const section = &scores->sections[rank];
    Text_PutGaijiString(22, 2, Text_ToGaiji(m_ViewTitle).glyphs, TRAM_GREEN);
    Text_PutGaijiString(40, 2, Text_ToGaiji(m_Ranks[rank]).glyphs, TRAM_GREEN);
    Text_PutText(8, 4, &assets->header, UINT16_MAX, TRAM_GREEN);
    for (int16_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        const HIGH_SCORE_RECORD *const record = &section->records[i];
        ASSERT(
            memchr(record->name_glyphs, 0, HIGH_SCORES_NAME_GLYPHS) != nullptr);
        ASSERT(record->shot_type < SHOT_TYPE_COUNT);
        const uint16_t y = 7 + i;
        Text_PutGaijiString(12, y, record->name_glyphs, TRAM_WHITE);
        Text_PutNumber(26, y, 8, record->score, TRAM_WHITE, false);
        Text_PutGaiji(
            44, y,
            record->stage == STAGE_ENDING //
                ? GAIJI_ALL
                : GAIJI_DIGIT_0 + record->stage,
            TRAM_WHITE);
        Text_PutText(
            48, y, &assets->shot_types[record->shot_type], UINT16_MAX,
            TRAM_WHITE);
        M_Number(56, y, record->year, 4);
        M_Character(60, y, '/');
        M_Number(61, y, (int8_t)record->month, 2);
        M_Character(63, y, '/');
        M_Number(64, y, (int8_t)record->day, 2);
    }
    for (int16_t i = 0; i < HIGH_SCORES_PLACES - 1; i++) {
        Text_PutGaiji(9, 7 + i, GAIJI_DIGIT_0 + 1 + i, TRAM_WHITE);
    }
    Text_PutGaiji(8, 16, GAIJI_DIGIT_0 + 1, TRAM_WHITE);
    Text_PutGaiji(10, 16, GAIJI_DIGIT_0, TRAM_WHITE);
}

static void M_Fill(void)
{
    Draw_ChargerSetColor(10);
    Draw_BoxFill(
        g_DrawClip, g_DrawClip->left, g_DrawClip->top, g_DrawClip->right,
        g_DrawClip->bottom);
    Draw_ChargerDisable();
}

static void M_ViewBegin(
    const HIGH_SCORES *const scores, const SETTINGS *const settings,
    const SCORES_ASSETS *const assets)
{
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Video_Clear();
    Palette_Import(assets->palette);
    Palette_Show();
    Draw_ClipSetScoreTable();
    M_Fill();
    M_Table(scores, settings, assets);
    Video_AccessPage(0);
    Video_ShowPage(1);
}

static void M_ViewFrame(const SCORES_ASSETS *const assets, const int16_t frame)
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
    M_EntryName(m_Menu.section, m_Menu.place, m_Menu.name_pos);
}

static void M_Move(const bool vertical, const int direction)
{
    M_Alphabet(TRAM_WHITE);
    uint8_t *const coord = vertical ? &m_Menu.row : &m_Menu.col;
    const int maximum = vertical ? 2 : 16;
    const int next = *coord + direction;
    *coord = next < 0 ? maximum : next > maximum ? 0 : next;
    M_Alphabet(0x85);
}

static SCORES_ENTRY_EVENTS M_Exit(void)
{
    m_Menu.phase = SCORES_ENTRY_DONE;
    return (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_COMPLETE, true };
}

int32_t Scores_GetMainScore(
    const int32_t internal_score, const uint16_t continues)
{
    return (int32_t)((uint32_t)internal_score * 10u + continues);
}

static void M_MenuInit(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
}

static SCORES_ENTRY_EVENTS M_MenuBegin(
    HIGH_SCORE_SECTION *const section, const SCORES_RUN *const run,
    const bool ending)
{
    M_MenuInit();
    m_Menu.section = section;
    m_Menu.place = -1;
    if (section->records[HIGH_SCORES_PLACES - 1].score <= run->score) {
        int place = HIGH_SCORES_PLACES - 1;
        while (place > 0 && section->records[place - 1].score <= run->score) {
            place--;
        }
        for (int shift = HIGH_SCORES_PLACES - 1; shift > place; shift--) {
            HIGH_SCORE_RECORD *const dest = &section->records[shift];
            const HIGH_SCORE_RECORD *const src = &section->records[shift - 1];
            dest->score = src->score;
            memcpy(
                dest->name_glyphs, src->name_glyphs,
                HIGH_SCORES_NAME_GLYPHS - 1);
            dest->stage = src->stage;
            dest->year = src->year;
            dest->month = src->month;
            dest->day = src->day;
            dest->shot_type = src->shot_type;
        }
        HIGH_SCORE_RECORD *const record = &section->records[place];
        record->score = run->score;
        record->stage = run->stage;
        record->year = run->year;
        record->day = run->day;
        record->month = run->month;
        record->shot_type = run->shot_type;
        memset(record->name_glyphs, 0xda, HIGH_SCORES_NAME_GLYPHS - 1);
        m_Menu.place = place;
    }
    M_EntryTable(section, ending, m_Menu.place);
    m_Menu.input_locked = 1;
    m_Menu.phase =
        m_Menu.place < 0 ? SCORES_ENTRY_UNQUALIFIED : SCORES_ENTRY_READ;
    const SCORES_ENTRY_RESULT result =
        m_Menu.place < 0 ? SCORES_ENTRY_WAIT_KEY : SCORES_ENTRY_INPUT;
    return (SCORES_ENTRY_EVENTS) { result, false };
}

static SCORES_ENTRY_EVENTS M_MenuStep(const uint16_t keys)
{
    if (m_Menu.phase == SCORES_ENTRY_DONE) {
        return (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_COMPLETE, false };
    }
    if (m_Menu.phase == SCORES_ENTRY_UNQUALIFIED) {
        m_Menu.phase = SCORES_ENTRY_DONE;
        return (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_COMPLETE, false };
    }
    if (m_Menu.phase == SCORES_ENTRY_TAIL) {
        m_Menu.input_locked = m_Menu.keys;
        if (m_Menu.input_locked != 0) {
            m_Menu.input_delay++;
            if (m_Menu.input_delay > 30 && (m_Menu.input_delay & 1) == 0) {
                m_Menu.input_locked = 0;
            }
        } else {
            m_Menu.input_delay = 0;
        }
        m_Menu.phase = SCORES_ENTRY_READ;
        return (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_INPUT, false };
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
        uint8_t *const name = m_Menu.section->records[m_Menu.place].name_glyphs;
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            if (m_Menu.row != 2 || m_Menu.col < 13) {
                name[m_Menu.name_pos] = M_Letter(m_Menu.col, m_Menu.row);
                if (m_Menu.name_pos == 5) {
                    M_Alphabet(TRAM_WHITE);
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
    m_Menu.phase = SCORES_ENTRY_TAIL;
    return (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_FRAME, false };
}

static SCORES_ENTRY_EVENTS M_Complete(void)
{
    const SCORES_ENTRY_EVENTS events = m_Entry.events;
    m_Entry.events.save_section = false;
    return events;
}

// Starts the name entry for a run's score and date; a score that does not
// qualify only waits for release and press.
static void M_BeginEntry(
    HIGH_SCORE_SECTION *const section, const SCORES_RUN *const run,
    const bool ending, const INPUT_SAMPLE *const input)
{
    memset(&m_Entry, 0, sizeof(m_Entry));
    M_MenuInit();
    Hud_WipePlayfield();
    m_Entry.events = M_MenuBegin(section, run, ending);
    if (m_Entry.events.result == SCORES_ENTRY_WAIT_KEY) {
        Wait_Key(&m_Entry.wait, input);
    }
}

// Runs one frame; a completed entry requests save_section once.
static SCORES_ENTRY_EVENTS M_UpdateEntry(const INPUT_SAMPLE *const input)
{
    while (true) {
        switch (m_Entry.events.result) {
        case SCORES_ENTRY_INPUT:
            m_Entry.events = M_MenuStep(Input_Sense(input));
            if (m_Entry.events.result == SCORES_ENTRY_COMPLETE) {
                return M_Complete();
            }
            Wait_Delay(&m_Entry.wait, 1);
            return m_Entry.events;
        case SCORES_ENTRY_FRAME:
            if (!Wait_Ready(&m_Entry.wait, nullptr, 0)) {
                return m_Entry.events;
            }
            m_Entry.events = M_MenuStep(0);
            break;
        case SCORES_ENTRY_WAIT_KEY:
            if (Wait_Ready(&m_Entry.wait, input, 0)) {
                m_Entry.events = M_MenuStep(0);
                return M_Complete();
            }
            return m_Entry.events;
        case SCORES_ENTRY_COMPLETE:
            return M_Complete();
        }
    }
}

// Shows the scores for duration+1 frames and a 20-frame hold.
static void M_BeginView(
    const HIGH_SCORES *const scores, const SETTINGS *const settings,
    const SCORES_ASSETS *const assets, const uint16_t duration)
{
    ASSERT(duration <= 32766);
    memset(&m_Viewer, 0, sizeof(m_Viewer));
    m_Viewer.assets = assets;
    m_Viewer.duration = duration;
    m_Viewer.visible_page = 1;
    M_ViewBegin(scores, settings, assets);
}

// Runs one frame; after a clear poll, the next nonzero mask exits.
static SCORES_VIEW_EVENTS M_UpdateView(const uint16_t keys)
{
    if (m_Viewer.phase == SCORES_VIEW_DONE) {
        return (SCORES_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == SCORES_VIEW_HOLD) {
        M_ViewEnd();
        m_Viewer.phase = SCORES_VIEW_DONE;
        return (SCORES_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == SCORES_VIEW_FLIP) {
        const uint8_t drawing_page = m_Viewer.visible_page;
        m_Viewer.visible_page ^= 1;
        M_ViewFlip(drawing_page, m_Viewer.visible_page);
        m_Viewer.phase = m_Viewer.frame > m_Viewer.duration //
            ? SCORES_VIEW_EXIT
            : SCORES_VIEW_POLL;
    }
    if (m_Viewer.phase == SCORES_VIEW_POLL) {
        if (!m_Viewer.input_allowed && keys == 0) {
            m_Viewer.input_allowed = true;
        } else if (m_Viewer.input_allowed && keys != 0) {
            m_Viewer.phase = SCORES_VIEW_EXIT;
        }
        if (m_Viewer.phase == SCORES_VIEW_POLL) {
            m_Viewer.frame++;
            M_ViewFrame(m_Viewer.assets, m_Viewer.frame);
            m_Viewer.phase = SCORES_VIEW_FLIP;
            return (SCORES_VIEW_EVENTS) { .wait_frames = 1 };
        }
    }
    m_Viewer.phase = SCORES_VIEW_HOLD;
    return (SCORES_VIEW_EVENTS) { .wait_frames = 20 };
}

// Holds the browse's frame wait.
static WAIT m_BrowseWait;

// Holds whether the entry follows the ending, which returns to the title.
static bool m_Ending;

static void M_EntryUpdate(void)
{
    const SCORES_ENTRY_EVENTS events = M_UpdateEntry(g_Input);
    if (events.save_section) {
        m_SavePending = true;
    }
    if (events.result == SCORES_ENTRY_COMPLETE) {
        Scene_Request(m_Ending ? SCENE_TITLE : SCENE_GAMEPLAY);
    }
}

static RESULT M_EntryBegin(const SCENE from)
{
    const SESSION *const session = g_Session;
    m_Ending = from == SCENE_ENDING;
    if (!m_Ending) {
        Score_Set(session->score);
    }
    Palette_SetTone(50);
    const uint32_t date = g_Input->date != 0 ? g_Input->date : 19000101;
    const SCORES_RUN run = {
        .score = session->score,
        .stage = m_Ending ? STAGE_ENDING : (uint8_t)(session->stage + 1),
        .shot_type = session->shot_type,
        .year = (int16_t)(date / 10000),
        .day = (uint8_t)(date % 100),
        .month = (uint8_t)(date / 100 % 100),
    };
    M_BeginEntry(&m_Scores.sections[session->rank], &run, m_Ending, g_Input);
    M_EntryUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_EntryBegin,
    .update = M_EntryUpdate,
};

static void M_BrowseStep(void)
{
    const SCORES_VIEW_EVENTS events = M_UpdateView(Input_Sense(g_Input));
    if (events.done) {
        Scene_Request(SCENE_TITLE);
    } else {
        Wait_Delay(&m_BrowseWait, events.wait_frames);
    }
}

static RESULT M_BrowseBegin(const SCENE from)
{
    Program_Enter(from);
    memset(&m_BrowseWait, 0, sizeof(m_BrowseWait));
    const bool demo = from == SCENE_GAMEPLAY;
    if (demo) {
        Title_BeginProgram();
        Palette_SetTone(100);
    }
    M_BeginView(&m_Scores, &g_Settings, &g_Assets->scores, demo ? 350 : 2000);
    M_BrowseStep();
    return OK;
}

static void M_BrowseUpdate(void)
{
    if (Wait_Ready(&m_BrowseWait, nullptr, 0)) {
        Wait_Cancel(&m_BrowseWait);
        M_BrowseStep();
    }
}

// Reads CP932 for text into a text RAM field, with the zero terminator
// as part of the field when terminated.
static RESULT M_LoadText(
    const char *const text, const bool terminated,
    const ALLOCATOR *const allocator, TEXT_STRING *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes) + (terminated ? 1 : 0);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result = Text_ReadString(&reader, size, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

// The score view's header. Its zero terminator is part of the field,
// which reads past zeros.
static const char m_Header[] =
    "      お名前　　　　　　得点　　　 STAGE  TYPE   日付";

static const char *const m_ShotTypes[] = {
    "高機動",
    "防御",
    "攻撃",
};

RESULT Scores_LoadAssets(
    VFS *const files, const ALLOCATOR *const allocator,
    SCORES_ASSETS *const assets)
{
    PATTERN_BANK bank;
    MUST(Sprites_LoadScoreHeader(files, allocator, &bank));
    memcpy(assets->logo, bank.entries, sizeof(assets->logo));

    uint8_t colors[16][3];
    Palette_GetDefaultColors(colors);
    READER rgb;
    MUST(Vfs_Open(files, "op_h.rgb", VFS_STREAM, &rgb));
    const RESULT loaded = Pictures_ReadPalette(&rgb, colors);
    Reader_Close(&rgb);
    MUST(loaded);
    for (size_t i = 0; i < 16; i++) {
        assets->palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    MUST(M_LoadText(m_Header, true, allocator, &assets->header));
    for (size_t i = 0; i < ARRAY_SIZE(m_ShotTypes); i++) {
        MUST(M_LoadText(
            m_ShotTypes[i], false, allocator, &assets->shot_types[i]));
    }
    return OK;
}

// Loads the high scores once for both scenes.
static RESULT M_BrowseInit(void)
{
    m_SavePending = false;
    return Saves_LoadScores(Shell_GetFiles(), Shell_GetUserFiles(), &m_Scores);
}

const SCENE_STRATEGY g_SceneScoreBrowse = {
    .init = M_BrowseInit,
    .begin = M_BrowseBegin,
    .update = M_BrowseUpdate,
};

int8_t Scores_MarkClear(
    const uint8_t shot_type, const bool extra, const uint16_t continues_used)
{
    const int8_t place =
        Saves_MarkClear(&m_Scores, shot_type, extra, continues_used);
    m_SavePending |= place >= 0;
    return place;
}

RESULT Scores_FlushSaves(void)
{
    if (!m_SavePending) {
        return OK;
    }
    m_SavePending = false;
    return Saves_SaveScores(Shell_GetUserFiles(), &m_Scores);
}
