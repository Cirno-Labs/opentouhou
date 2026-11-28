#include "th02/screens/scores.h"

#include "th02/display/text.h"
#include "th02/hud.h"
#include "th02/wait.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    HIGH_SCORE_ENTRY_READ,
    HIGH_SCORE_ENTRY_TAIL,
    HIGH_SCORE_ENTRY_UNQUALIFIED,
    HIGH_SCORE_ENTRY_DONE,
} HIGH_SCORE_ENTRY_PHASE;

typedef struct {
    HIGH_SCORE_SECTION *section;
    uint16_t keys;
    uint16_t input_locked;
    uint8_t input_delay;
    uint8_t col;
    uint8_t row;
    uint8_t name_pos;
    int8_t place;
    HIGH_SCORE_ENTRY_PHASE phase;
} HIGH_SCORE_ENTRY_MENU;

typedef struct {
    HIGH_SCORE_ENTRY_EVENTS event;
    WAIT wait;
} HIGH_SCORE_ENTRY;

static const uint8_t m_Alphabet[3][17] = {
    { 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5,
      0xb7, 0xb6, 0xb8, 0xb9, 0xba },
    { 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xc0, 0xc1, 0xc2, 0xc3, 0xda, 0xdb, 0xdc,
      0xdd, 0xde, 0xe0, 2, 3 },
    { 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xe1, 0xe2,
      0xe3, 0xe4, 0xe5, 0xe6, 0xe7 },
};

static HIGH_SCORE_ENTRY_MENU m_Menu;
static HIGH_SCORE_ENTRY m_Entry;

typedef enum {
    HIGH_SCORE_VIEW_POLL,
    HIGH_SCORE_VIEW_FLIP,
    HIGH_SCORE_VIEW_EXIT,
    HIGH_SCORE_VIEW_HOLD,
    HIGH_SCORE_VIEW_DONE,
} HIGH_SCORE_VIEW_PHASE;

typedef struct {
    const HIGH_SCORE_VIEW_ASSETS *assets;
    HIGH_SCORE_VIEW_PHASE phase;
    int16_t frame;
    uint16_t duration;
    uint8_t visible_page;
    bool input_allowed;
} HIGH_SCORE_VIEWER;

static HIGH_SCORE_VIEWER m_Viewer;

static const uint8_t m_Title[] = { 0xb1, 0xb2, 0xcf, 0xbc, 0xac,
                                   0xb8, 0xbb, 0xae, 0 };
static const uint8_t m_NameHeader[] = { 0xb6, 0xaa, 0xb7, 0xae, 0 };
static const uint8_t m_Point[] = { 0xb9, 0xb8, 0xb2, 0xb6, 0xbd, 0 };
static const uint8_t m_Stage[] = { 0xbc, 0xbd, 0 };

static void M_NameString(
    const HIGH_SCORE_SECTION *const section, const int8_t place,
    const uint16_t attribute)
{
    const uint8_t *const name = section->records[place].name_glyphs;
    ASSERT(memchr(name, 0, HIGH_SCORES_NAME_GLYPHS) != nullptr);
    Text_PutGaijiString(10, 6 + place, name, attribute);
}

static void M_EntryAlphabet(
    const uint8_t col, const uint8_t row, const uint16_t attribute)
{
    Text_PutGaiji(10 + col * 2, 18 + row, Scores_Alphabet(col, row), attribute);
}

static void M_EntryTable(
    const HIGH_SCORE_SECTION *const section, const bool ending,
    const int8_t place)
{
    ASSERT(place >= -1 && place < HIGH_SCORES_PLACES);
    Text_PutGaijiString(20, 2, m_Title, TRAM_GREEN);
    Text_PutGaijiString(12, 4, m_NameHeader, TRAM_GREEN);
    Text_PutGaijiString(27 + ending, 4, m_Point, TRAM_GREEN);
    Text_PutGaijiString(41 + ending, 4, m_Stage, TRAM_GREEN);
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
            record->stage == 127 ? GAIJI_ALL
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

static const uint8_t m_ViewTitle[] = { 0xb1, 0xb2, 0xcf, 0xbc, 0xac,
                                       0xb8, 0xbb, 0xae, 0 };
static const uint8_t m_Ranks[4][8] = {
    { 0xcf, 0xae, 0xaa, 0xbc, 0xc2, 0xcf, 0xcf, 0 },
    { 0xb6, 0xb8, 0xbb, 0xb7, 0xaa, 0xb5, 0xcf, 0 },
    { 0xcf, 0xb1, 0xaa, 0xbb, 0xad, 0xcf, 0xcf, 0 },
    { 0xb5, 0xbe, 0xb6, 0xaa, 0xbd, 0xb2, 0xac, 0 },
};

static void M_Character(const uint16_t x, const uint16_t y, const uint8_t code)
{
    const TRAM_CHARACTER character = { .code = code };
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
    const HIGH_SCORES *const scores, const TH02_SETTINGS *const settings,
    const HIGH_SCORE_VIEW_ASSETS *const assets)
{
    const int32_t rank = settings->difficulty;
    ASSERT(rank >= 0 && rank < 4);
    const HIGH_SCORE_SECTION *const section = &scores->sections[rank];
    Text_PutGaijiString(22, 2, m_ViewTitle, TRAM_GREEN);
    Text_PutGaijiString(40, 2, m_Ranks[rank], TRAM_GREEN);
    Text_PutText(8, 4, &assets->header, UINT16_MAX, TRAM_GREEN);
    for (int16_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        const HIGH_SCORE_RECORD *const record = &section->records[i];
        ASSERT(
            memchr(record->name_glyphs, 0, HIGH_SCORES_NAME_GLYPHS) != nullptr);
        ASSERT(record->shot_type < 3);
        const uint16_t y = 7 + i;
        Text_PutGaijiString(12, y, record->name_glyphs, TRAM_WHITE);
        Text_PutNumber(26, y, 8, record->score, TRAM_WHITE, false);
        Text_PutGaiji(
            44, y,
            record->stage == 127 ? GAIJI_ALL : GAIJI_DIGIT_0 + record->stage,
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
        g_Clip, g_Clip->left, g_Clip->top, g_Clip->right, g_Clip->bottom);
    Draw_ChargerOff();
}

static void M_ViewBegin(
    const HIGH_SCORES *const scores, const TH02_SETTINGS *const settings,
    const HIGH_SCORE_VIEW_ASSETS *const assets)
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

static void M_ViewFrame(
    const HIGH_SCORE_VIEW_ASSETS *const assets, const int16_t frame)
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

static HIGH_SCORE_ENTRY_EVENTS M_Exit(void)
{
    m_Menu.phase = HIGH_SCORE_ENTRY_DONE;
    return (HIGH_SCORE_ENTRY_EVENTS) { HIGH_SCORE_ENTRY_COMPLETE, true };
}

int32_t Scores_MainScore(const int32_t internal_score, const uint16_t continues)
{
    return (int32_t)((uint32_t)internal_score * 10u + continues);
}

uint8_t Scores_Alphabet(const uint8_t col, const uint8_t row)
{
    ASSERT(col < 17 && row < 3);
    return m_Alphabet[row][col];
}

static void M_MenuInit(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
}

static HIGH_SCORE_ENTRY_EVENTS M_MenuBegin(
    HIGH_SCORE_SECTION *const section, const SCORE_RUN *const run,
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
        m_Menu.place < 0 ? HIGH_SCORE_ENTRY_UNQUALIFIED : HIGH_SCORE_ENTRY_READ;
    return (HIGH_SCORE_ENTRY_EVENTS) { m_Menu.place < 0
                                           ? HIGH_SCORE_ENTRY_WAIT_KEY
                                           : HIGH_SCORE_ENTRY_INPUT,
                                       false };
}

static HIGH_SCORE_ENTRY_EVENTS M_MenuStep(const uint16_t keys)
{
    if (m_Menu.phase == HIGH_SCORE_ENTRY_DONE) {
        return (HIGH_SCORE_ENTRY_EVENTS) { HIGH_SCORE_ENTRY_COMPLETE, false };
    }
    if (m_Menu.phase == HIGH_SCORE_ENTRY_UNQUALIFIED) {
        m_Menu.phase = HIGH_SCORE_ENTRY_DONE;
        return (HIGH_SCORE_ENTRY_EVENTS) { HIGH_SCORE_ENTRY_COMPLETE, false };
    }
    if (m_Menu.phase == HIGH_SCORE_ENTRY_TAIL) {
        m_Menu.input_locked = m_Menu.keys;
        if (m_Menu.input_locked != 0) {
            m_Menu.input_delay++;
            if (m_Menu.input_delay > 30 && (m_Menu.input_delay & 1) == 0) {
                m_Menu.input_locked = 0;
            }
        } else {
            m_Menu.input_delay = 0;
        }
        m_Menu.phase = HIGH_SCORE_ENTRY_READ;
        return (HIGH_SCORE_ENTRY_EVENTS) { HIGH_SCORE_ENTRY_INPUT, false };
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
                name[m_Menu.name_pos] = Scores_Alphabet(m_Menu.col, m_Menu.row);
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
    m_Menu.phase = HIGH_SCORE_ENTRY_TAIL;
    return (HIGH_SCORE_ENTRY_EVENTS) { HIGH_SCORE_ENTRY_FRAME, false };
}

static HIGH_SCORE_ENTRY_EVENTS M_Complete(void)
{
    const HIGH_SCORE_ENTRY_EVENTS event = m_Entry.event;
    m_Entry.event.save_section = false;
    return event;
}

void Scores_InitEntry(void)
{
    memset(&m_Entry, 0, sizeof(m_Entry));
    M_MenuInit();
}

void Scores_BeginEntry(
    HIGH_SCORE_SECTION *const section, const SCORE_RUN *const run,
    const bool ending, const TH02_INPUT *const input)
{
    Scores_InitEntry();
    Hud_WipePlayfield();
    m_Entry.event = M_MenuBegin(section, run, ending);
    if (m_Entry.event.result == HIGH_SCORE_ENTRY_WAIT_KEY) {
        Wait_Key(&m_Entry.wait, input);
    }
}

HIGH_SCORE_ENTRY_EVENTS Scores_UpdateEntry(const TH02_INPUT *const input)
{
    for (;;) {
        switch (m_Entry.event.result) {
        case HIGH_SCORE_ENTRY_INPUT:
            m_Entry.event = M_MenuStep(Input_Sense(input));
            if (m_Entry.event.result == HIGH_SCORE_ENTRY_COMPLETE) {
                return M_Complete();
            }
            Wait_Delay(&m_Entry.wait, 1);
            return m_Entry.event;
        case HIGH_SCORE_ENTRY_FRAME:
            if (!Wait_Ready(&m_Entry.wait, nullptr, 0)) {
                return m_Entry.event;
            }
            m_Entry.event = M_MenuStep(0);
            break;
        case HIGH_SCORE_ENTRY_WAIT_KEY:
            if (Wait_Ready(&m_Entry.wait, input, 0)) {
                m_Entry.event = M_MenuStep(0);
                return M_Complete();
            }
            return m_Entry.event;
        case HIGH_SCORE_ENTRY_COMPLETE:
            return M_Complete();
        }
    }
}

void Scores_InitView(void)
{
    memset(&m_Viewer, 0, sizeof(m_Viewer));
}

void Scores_BeginView(
    const HIGH_SCORES *const scores, const TH02_SETTINGS *const settings,
    const HIGH_SCORE_VIEW_ASSETS *const assets, const uint16_t duration)
{
    ASSERT(duration <= 32766);
    Scores_InitView();
    m_Viewer.assets = assets;
    m_Viewer.duration = duration;
    m_Viewer.visible_page = 1;
    if (assets != nullptr) {
        M_ViewBegin(scores, settings, assets);
    }
}

HIGH_SCORE_VIEW_EVENTS Scores_UpdateView(const uint16_t keys)
{
    if (m_Viewer.phase == HIGH_SCORE_VIEW_DONE) {
        return (HIGH_SCORE_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == HIGH_SCORE_VIEW_HOLD) {
        if (m_Viewer.assets != nullptr) {
            M_ViewEnd();
        }
        m_Viewer.phase = HIGH_SCORE_VIEW_DONE;
        return (HIGH_SCORE_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == HIGH_SCORE_VIEW_FLIP) {
        const uint8_t drawing_page = m_Viewer.visible_page;
        m_Viewer.visible_page ^= 1;
        if (m_Viewer.assets != nullptr) {
            M_ViewFlip(drawing_page, m_Viewer.visible_page);
        }
        m_Viewer.phase = m_Viewer.frame > m_Viewer.duration
            ? HIGH_SCORE_VIEW_EXIT
            : HIGH_SCORE_VIEW_POLL;
    }
    if (m_Viewer.phase == HIGH_SCORE_VIEW_POLL) {
        if (!m_Viewer.input_allowed && keys == 0) {
            m_Viewer.input_allowed = true;
        } else if (m_Viewer.input_allowed && keys != 0) {
            m_Viewer.phase = HIGH_SCORE_VIEW_EXIT;
        }
        if (m_Viewer.phase == HIGH_SCORE_VIEW_POLL) {
            m_Viewer.frame++;
            if (m_Viewer.assets != nullptr) {
                M_ViewFrame(m_Viewer.assets, m_Viewer.frame);
            }
            m_Viewer.phase = HIGH_SCORE_VIEW_FLIP;
            return (HIGH_SCORE_VIEW_EVENTS) { .wait_frames = 1 };
        }
    }
    m_Viewer.phase = HIGH_SCORE_VIEW_HOLD;
    return (HIGH_SCORE_VIEW_EVENTS) { .wait_frames = 20 };
}
