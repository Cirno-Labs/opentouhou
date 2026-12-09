#include "th04/scenes/name_entry.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    NAME_ENTRY_START,
    NAME_ENTRY_FADE_IN,
    NAME_ENTRY_EDIT,
    NAME_ENTRY_RELEASE_POLL,
    NAME_ENTRY_RELEASE_SENSE,
    NAME_ENTRY_PRESS_POLL,
    NAME_ENTRY_PRESS_SENSE,
    NAME_ENTRY_FADE_OUT,
    NAME_ENTRY_COMPLETE,
} NAME_ENTRY_PHASE;

static const uint8_t m_Alphabet[51] = {
    0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4,
    0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
    0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0x03, 0x06, 0x07, 0x08, 0x0c,
    0x0f, 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9,
    0xe6, 0xe7, 0xe8, 0xce, 0xcf, 0xcd, 0xd5,
};

static struct {
    const NAME_ENTRY_ASSETS *assets;
    const TEXT_GLYPH *gaiji;
    WAIT wait;
    FADE fade;
    NAME_ENTRY_PHASE phase;
    uint16_t input_lock;
    int16_t column;
    int16_t row;
    uint8_t name_cursor;
    uint8_t place;
    uint8_t rank;
    uint8_t repeat;
    bool failed;
} m_NameEntry;

static void M_Numeral(
    const int16_t left, const int16_t top, const uint16_t pattern)
{
    const uint16_t scaled = (uint16_t)(pattern * 2u);
    if (scaled < 40) {
        Draw_Pattern(&m_NameEntry.assets->numerals, scaled / 2, left, top);
    }
}

static RESULT M_Table(const CHARACTER character)
{
    const HIGH_SCORE_LIST *const list = &g_HighScores->first;
    for (uint8_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        uint8_t name[HIGH_SCORE_LIST_BYTES];
        size_t length;
        MUST(Saves_GetName(list, place, name, &length));
        const bool selected =
            place == m_NameEntry.place && character == g_Session->character;
        const int16_t left = character == CHARACTER_REIMU ? 16 : 320;
        const int16_t top = place == 0 ? 96 : place * 16 + 112;
        Draw_GaijiString(
            m_NameEntry.gaiji, left + 2, top + 2, 16, name, length, 14);
        if (selected) {
            Text_PutGaijiText(left / 8, top / 16, name, length, TEXT_RED);
        } else {
            Draw_GaijiString(
                m_NameEntry.gaiji, left, top, 16, name, length, 12);
        }
        const int bank = selected ? 10 : 0;
        const int high = (int)list->scores[place][7] - 0xa0;
        int16_t x = character == CHARACTER_REIMU ? 172 : 480;
        if (high >= 10) {
            M_Numeral(x - 32, top, (uint16_t)(high / 10 + bank));
        }
        M_Numeral(x - 16, top, (uint16_t)(high % 10 + bank));
        for (int digit = 6; digit >= 0; digit--, x += 16) {
            M_Numeral(
                x, top,
                (uint16_t)((int)list->scores[place][digit] + bank - 0xa0));
        }
        const uint8_t stage = list->stages[place];
        const int16_t stage_x = character == CHARACTER_REIMU ? 292 : 600;
        Draw_GaijiString(
            m_NameEntry.gaiji, stage_x + 2, top + 2, 16, &stage, 1, 14);
        Draw_GaijiString(
            m_NameEntry.gaiji, stage_x, top, 16, &stage, 1, selected ? 7 : 12);
    }
    return OK;
}

static void M_Alphabet(const uint16_t attribute)
{
    Text_PutGaiji(
        m_NameEntry.column * 2 + 23, m_NameEntry.row + 18,
        m_Alphabet[m_NameEntry.row * 17 + m_NameEntry.column], attribute);
}

static RESULT M_Name(void)
{
    uint8_t name[HIGH_SCORE_LIST_BYTES];
    size_t length;
    const HIGH_SCORE_LIST *const list = &g_HighScores->first;
    MUST(Saves_GetName(list, m_NameEntry.place, name, &length));
    const int16_t column = g_Session->character == CHARACTER_REIMU ? 2 : 40;
    const int16_t row = m_NameEntry.place == 0 ? 6 : m_NameEntry.place + 7;
    const int16_t left = column * 8;
    const int16_t top = row * 16 + 2;
    Video_AccessPage(0);
    Video_CopyRect(1, left, top, 128, 16, left, top);
    Draw_GaijiString(m_NameEntry.gaiji, left + 2, top, 16, name, length, 14);
    Text_PutGaijiText(column, row, name, length, TEXT_RED);
    Text_PutGaiji(
        column + m_NameEntry.name_cursor * 2, row,
        list->names[m_NameEntry.place][m_NameEntry.name_cursor],
        TEXT_RED | TEXT_REVERSE);
    return OK;
}

static void M_SetGlyph(const uint8_t glyph)
{
    const uint8_t place = m_NameEntry.place;
    HighScores_Edit()->first.names[place][m_NameEntry.name_cursor] = glyph;
}

static RESULT M_Back(void)
{
    M_SetGlyph(2);
    if (m_NameEntry.name_cursor != 0) {
        m_NameEntry.name_cursor--;
    }
    return M_Name();
}

static void M_Exit(void)
{
    Text_Clear(0);
    Fade_Begin(&m_NameEntry.fade, PALETTE_FADE_TO_BLACK, 1);
    m_NameEntry.phase = NAME_ENTRY_FADE_OUT;
}

static RESULT M_Edit(const INPUT_SAMPLE *const sample)
{
    Input_Accumulate(sample);
    const uint16_t keys = g_Input->actions;
    if (m_NameEntry.input_lock == 0) {
        if ((keys & 15) != 0) {
            M_Alphabet(TEXT_WHITE);
            if ((keys & GAME_KEY_UP) != 0) {
                m_NameEntry.row--;
            }
            if ((keys & GAME_KEY_DOWN) != 0) {
                m_NameEntry.row++;
            }
            if ((keys & GAME_KEY_LEFT) != 0) {
                m_NameEntry.column--;
            }
            if ((keys & GAME_KEY_RIGHT) != 0) {
                m_NameEntry.column++;
            }
            if (m_NameEntry.row < 0) {
                m_NameEntry.row = 2;
            } else if (m_NameEntry.row > 2) {
                m_NameEntry.row = 0;
            }
            if (m_NameEntry.column < 0) {
                m_NameEntry.column = 16;
            } else if (m_NameEntry.column > 16) {
                m_NameEntry.column = 0;
            }
            M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
        }
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            const uint8_t glyph =
                m_Alphabet[m_NameEntry.row * 17 + m_NameEntry.column];
            if (glyph == 0xd5) {
                HighScores_QueueSave();
                M_Exit();
                return OK;
            }
            if (glyph == 0xce) {
                MUST(M_Back());
            } else if (glyph == 0xcf) {
                if (m_NameEntry.name_cursor < HIGH_SCORE_NAME_LENGTH - 1) {
                    m_NameEntry.name_cursor++;
                }
                MUST(M_Name());
            } else {
                M_SetGlyph(glyph == 0xcd ? 2 : glyph);
                if (m_NameEntry.name_cursor == HIGH_SCORE_NAME_LENGTH - 1) {
                    M_Alphabet(TEXT_WHITE);
                    m_NameEntry.column = 16;
                    m_NameEntry.row = 2;
                    M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
                } else {
                    m_NameEntry.name_cursor++;
                }
                MUST(M_Name());
            }
        }
        if ((keys & GAME_KEY_BOMB) != 0) {
            MUST(M_Back());
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            HighScores_QueueSave();
            M_Exit();
            return OK;
        }
        m_NameEntry.input_lock = keys;
    } else if (keys == m_NameEntry.input_lock) {
        m_NameEntry.repeat++;
        if (m_NameEntry.repeat > 30 && (m_NameEntry.repeat & 1) == 0) {
            m_NameEntry.input_lock = 0;
        }
    } else {
        if (keys == 0) {
            m_NameEntry.input_lock = 0;
        }
        m_NameEntry.repeat = 0;
    }
    Input_KeepSample(sample);
    Wait_Delay(&m_NameEntry.wait, 1);
    return OK;
}

static RESULT M_Start(void)
{
    const SESSION *const session = g_Session;
    Palette_SetTone(0);
    Video_AccessPage(1);
    Palette_Import(m_NameEntry.assets->background.palette);
    Palette_Show();
    Draw_Picture(&m_NameEntry.assets->background, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    if (m_NameEntry.assets->numerals.has_palette) {
        Palette_Import(m_NameEntry.assets->numerals.palette);
    }
    const CHARACTER other = (CHARACTER)(1 - session->character);
    HighScores_LoadList(other, m_NameEntry.rank);
    MUST(M_Table(other));
    HighScores_LoadList(session->character, m_NameEntry.rank);
    if (session->options.turbo || m_NameEntry.rank == 4) {
        HIGH_SCORE_LIST *const list = &HighScores_Edit()->first;
        m_NameEntry.place = Saves_InsertHighScore(
            list, session->score, session->stage, session->end_sequence);
    }
    MUST(M_Table(session->character));
    if (!session->options.turbo && m_NameEntry.rank != 4) {
        const FONTS_TEXT *const text = &m_NameEntry.assets->slow_notice;
        const bool fix = g_Session->options.fix_bold_text;
        Draw_Text(text->glyphs, text->count, 124, 196, 9, 2, 16, fix);
        Draw_Text(text->glyphs, text->count, 120, 192, 2, 2, 16, fix);
    }
    if (session->end_sequence == END_SEQUENCE_GOOD
        || session->end_sequence == END_SEQUENCE_EXTRA
        || m_NameEntry.rank == 0) {
        HighScores_MarkClear(session->shot);
    }
    Audio_StopSong();
    Audio_LoadSong(MUSIC_NAME);
    Audio_StartSong();
    Fade_Begin(&m_NameEntry.fade, PALETTE_FADE_FROM_BLACK, 2);
    m_NameEntry.phase = NAME_ENTRY_FADE_IN;
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_Ready(&m_NameEntry.wait)) {
            return OK;
        }
        m_NameEntry.wait.kind = WAIT_READY;
        switch (m_NameEntry.phase) {
        case NAME_ENTRY_START:
            MUST(M_Start());
            break;
        case NAME_ENTRY_FADE_IN:
            if (!Fade_Update(&m_NameEntry.fade)) {
                return OK;
            }
            if (m_NameEntry.place == HIGH_SCORE_NO_ENTRY) {
                HighScores_QueueSave();
                m_NameEntry.phase = NAME_ENTRY_RELEASE_POLL;
            } else {
                for (int16_t row = 0; row < 3; row++) {
                    for (int16_t column = 0; column < 17; column++) {
                        Text_PutGaiji(
                            column * 2 + 23, row + 18,
                            m_Alphabet[row * 17 + column], TEXT_WHITE);
                    }
                }
                M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
                Input_KeepSample(sample);
                m_NameEntry.input_lock = 1;
                m_NameEntry.phase = NAME_ENTRY_EDIT;
            }
            break;
        case NAME_ENTRY_EDIT:
            MUST(M_Edit(sample));
            if (m_NameEntry.phase == NAME_ENTRY_EDIT) {
                return OK;
            }
            break;
        case NAME_ENTRY_RELEASE_POLL:
        case NAME_ENTRY_PRESS_POLL:
            Input_KeepSample(sample);
            m_NameEntry.phase = m_NameEntry.phase == NAME_ENTRY_RELEASE_POLL
                ? NAME_ENTRY_RELEASE_SENSE
                : NAME_ENTRY_PRESS_SENSE;
            Wait_Delay(&m_NameEntry.wait, 1);
            return OK;
        case NAME_ENTRY_RELEASE_SENSE:
            Input_Accumulate(sample);
            m_NameEntry.phase = g_Input->actions == 0 //
                ? NAME_ENTRY_PRESS_POLL
                : NAME_ENTRY_RELEASE_POLL;
            break;
        case NAME_ENTRY_PRESS_SENSE:
            Input_Accumulate(sample);
            if (g_Input->actions == 0) {
                m_NameEntry.phase = NAME_ENTRY_PRESS_POLL;
            } else {
                M_Exit();
            }
            break;
        case NAME_ENTRY_FADE_OUT:
            if (!Fade_Update(&m_NameEntry.fade)) {
                return OK;
            }
            m_NameEntry.phase = NAME_ENTRY_COMPLETE;
            break;
        case NAME_ENTRY_COMPLETE:
            return OK;
        }
    }
}

// Borrows assets and gaiji until End. Requires
// active MAINE Audio/HighScores owners. The parent owns the entry delay.
static void M_Begin(
    const NAME_ENTRY_ASSETS *const assets, const TEXT_GLYPH gaiji[256])
{
    const SESSION *const session = g_Session;
    ASSERT(m_NameEntry.assets == nullptr);
    memset(&m_NameEntry, 0, sizeof(m_NameEntry));
    m_NameEntry.assets = assets;
    m_NameEntry.gaiji = gaiji;
    m_NameEntry.place = HIGH_SCORE_NO_ENTRY;
    m_NameEntry.rank =
        session->stage == STAGE_EXTRA ? 4 : (uint8_t)session->options.rank;
}

// Drains ready work through the next original wait or completion. Saves the
// partial name on Cancel and saves unranked entries before acknowledgement.
// Skips individual unowned numeral lookups after WORD scaling; preserves
// owned aliases and stored bytes. Retains preceding effects on failure and
// permits only End. The parent services resident audio time.
static RESULT M_Step(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_NameEntry.assets != nullptr);
    *complete = false;
    FAIL_IF(m_NameEntry.failed, "NameEntry requires End after failure");
    const RESULT status = M_Update(sample);
    m_NameEntry.failed = !IS_OK(status);
    *complete = m_NameEntry.phase == NAME_ENTRY_COMPLETE;
    return status;
}

static void M_End(void)
{
    memset(&m_NameEntry, 0, sizeof(m_NameEntry));
}

static void M_SceneUpdate(void)
{
    bool complete;
    const RESULT result = M_Step(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return;
    }
    if (!complete) {
        return;
    }
    const END_SEQUENCE sequence = g_Session->end_sequence;
    if (sequence == END_SEQUENCE_EXTRA) {
        Palette_SetTone(0);
        Scene_Notify(SCENE_EVENT_OPEN_CONGRATULATIONS);
    } else if (sequence == END_SEQUENCE_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(SCENE_EVENT_RETURN_OPENING);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->name_entry, g_Assets->opening.gaiji);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneNameEntry = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
