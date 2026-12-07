#include "th04/screens/registration.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/saves.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    REGISTRATION_START,
    REGISTRATION_FADE_IN,
    REGISTRATION_EDIT,
    REGISTRATION_RELEASE_POLL,
    REGISTRATION_RELEASE_SENSE,
    REGISTRATION_PRESS_POLL,
    REGISTRATION_PRESS_SENSE,
    REGISTRATION_FADE_OUT,
    REGISTRATION_COMPLETE,
} REGISTRATION_PHASE;

static const uint8_t m_Alphabet[51] = {
    0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4,
    0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
    0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0x03, 0x06, 0x07, 0x08, 0x0c,
    0x0f, 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9,
    0xe6, 0xe7, 0xe8, 0xce, 0xcf, 0xcd, 0xd5,
};

static struct {
    const REGISTRATION_ASSETS *assets;
    const SESSION *session;
    const TEXT_GLYPH *gaiji;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE fade;
    REGISTRATION_PHASE phase;
    uint16_t input_lock;
    int16_t column;
    int16_t row;
    uint8_t name_cursor;
    uint8_t place;
    uint8_t rank;
    uint8_t repeat;
    bool failed;
} m_Registration;

static void M_Numeral(
    const int16_t left, const int16_t top, const uint16_t pattern)
{
    const uint16_t scaled = (uint16_t)(pattern * 2u);
    if (scaled < 40) {
        Draw_Pattern(&m_Registration.assets->numerals, scaled / 2, left, top);
    }
}

static RESULT M_Table(const CHARACTER character)
{
    const HIGH_SCORE_SECTION *const section = &g_HighScores->first;
    for (uint8_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        uint8_t name[HIGH_SCORES_SECTION_SIZE];
        size_t length;
        MUST(Saves_GetSectionName(place, name, &length));
        const bool selected = place == m_Registration.place
            && character == m_Registration.session->character;
        const int16_t left = character == CHARACTER_REIMU ? 16 : 320;
        const int16_t top = place == 0 ? 96 : place * 16 + 112;
        Draw_Gaiji(
            m_Registration.gaiji, name, length, left + 2, top + 2, 16, 14);
        if (selected) {
            Text_PutGaijiText(left / 8, top / 16, name, length, TEXT_RED);
        } else {
            Draw_Gaiji(m_Registration.gaiji, name, length, left, top, 16, 12);
        }
        const int bank = selected ? 10 : 0;
        const int high = (int)section->scores[place][7] - 0xa0;
        int16_t x = character == CHARACTER_REIMU ? 172 : 480;
        if (high >= 10) {
            M_Numeral(x - 32, top, (uint16_t)(high / 10 + bank));
        }
        M_Numeral(x - 16, top, (uint16_t)(high % 10 + bank));
        for (int digit = 6; digit >= 0; digit--, x += 16) {
            M_Numeral(
                x, top,
                (uint16_t)((int)section->scores[place][digit] + bank - 0xa0));
        }
        const uint8_t stage = section->stages[place];
        const int16_t stage_x = character == CHARACTER_REIMU ? 292 : 600;
        Draw_Gaiji(
            m_Registration.gaiji, &stage, 1, stage_x + 2, top + 2, 16, 14);
        Draw_Gaiji(
            m_Registration.gaiji, &stage, 1, stage_x, top, 16,
            selected ? 7 : 12);
    }
    return OK;
}

static void M_Alphabet(const uint16_t attribute)
{
    Text_PutGaiji(
        m_Registration.column * 2 + 23, m_Registration.row + 18,
        m_Alphabet[m_Registration.row * 17 + m_Registration.column], attribute);
}

static RESULT M_Name(void)
{
    uint8_t name[HIGH_SCORES_SECTION_SIZE];
    size_t length;
    MUST(Saves_GetSectionName(m_Registration.place, name, &length));
    const int16_t column =
        m_Registration.session->character == CHARACTER_REIMU ? 2 : 40;
    const int16_t row =
        m_Registration.place == 0 ? 6 : m_Registration.place + 7;
    const int16_t left = column * 8;
    const int16_t top = row * 16 + 2;
    Video_AccessPage(0);
    Video_CopyRect(1, left, top, 128, 16, left, top);
    Draw_Gaiji(m_Registration.gaiji, name, length, left + 2, top, 16, 14);
    Text_PutGaijiText(column, row, name, length, TEXT_RED);
    Text_PutGaiji(
        column + m_Registration.name_cursor * 2, row,
        g_HighScores->first
            .names[m_Registration.place][m_Registration.name_cursor],
        TEXT_RED | TEXT_REVERSE);
    return OK;
}

static RESULT M_Back(void)
{
    Saves_SetName(m_Registration.place, m_Registration.name_cursor, 2);
    if (m_Registration.name_cursor != 0) {
        m_Registration.name_cursor--;
    }
    return M_Name();
}

static void M_Exit(void)
{
    Text_Clear(0);
    Palette_BeginFade(
        &m_Registration.fade, m_Registration.clock, PALETTE_BLACK_OUT, 1);
    m_Registration.phase = REGISTRATION_FADE_OUT;
}

static RESULT M_Edit(const INPUT_SAMPLE *const sample)
{
    Input_Accumulate(m_Registration.input, sample);
    const uint16_t keys = m_Registration.input->actions;
    if (m_Registration.input_lock == 0) {
        if ((keys & 15) != 0) {
            M_Alphabet(TEXT_WHITE);
            if ((keys & GAME_KEY_UP) != 0) {
                m_Registration.row--;
            }
            if ((keys & GAME_KEY_DOWN) != 0) {
                m_Registration.row++;
            }
            if ((keys & GAME_KEY_LEFT) != 0) {
                m_Registration.column--;
            }
            if ((keys & GAME_KEY_RIGHT) != 0) {
                m_Registration.column++;
            }
            if (m_Registration.row < 0) {
                m_Registration.row = 2;
            } else if (m_Registration.row > 2) {
                m_Registration.row = 0;
            }
            if (m_Registration.column < 0) {
                m_Registration.column = 16;
            } else if (m_Registration.column > 16) {
                m_Registration.column = 0;
            }
            M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
        }
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            const uint8_t glyph =
                m_Alphabet[m_Registration.row * 17 + m_Registration.column];
            if (glyph == 0xd5) {
                MUST(Saves_SaveSection());
                M_Exit();
                return OK;
            }
            if (glyph == 0xce) {
                MUST(M_Back());
            } else if (glyph == 0xcf) {
                if (m_Registration.name_cursor < HIGH_SCORES_NAME_LENGTH - 1) {
                    m_Registration.name_cursor++;
                }
                MUST(M_Name());
            } else {
                Saves_SetName(
                    m_Registration.place, m_Registration.name_cursor,
                    glyph == 0xcd ? 2 : glyph);
                if (m_Registration.name_cursor == HIGH_SCORES_NAME_LENGTH - 1) {
                    M_Alphabet(TEXT_WHITE);
                    m_Registration.column = 16;
                    m_Registration.row = 2;
                    M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
                } else {
                    m_Registration.name_cursor++;
                }
                MUST(M_Name());
            }
        }
        if ((keys & GAME_KEY_BOMB) != 0) {
            MUST(M_Back());
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            MUST(Saves_SaveSection());
            M_Exit();
            return OK;
        }
        m_Registration.input_lock = keys;
    } else if (keys == m_Registration.input_lock) {
        m_Registration.repeat++;
        if (m_Registration.repeat > 30 && (m_Registration.repeat & 1) == 0) {
            m_Registration.input_lock = 0;
        }
    } else {
        if (keys == 0) {
            m_Registration.input_lock = 0;
        }
        m_Registration.repeat = 0;
    }
    Input_Reset(m_Registration.input, sample);
    Wait_Delay(&m_Registration.wait, m_Registration.clock, 1);
    return OK;
}

static RESULT M_Start(void)
{
    const SESSION *const session = m_Registration.session;
    Palette_SetTone(0);
    Video_AccessPage(1);
    Palette_Import(m_Registration.assets->background.palette);
    Palette_Show();
    Draw_Picture(&m_Registration.assets->background, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    if (m_Registration.assets->numerals.has_palette) {
        Palette_Import(m_Registration.assets->numerals.palette);
    }
    bool recreated;
    MUST(Saves_LoadSection(
        (CHARACTER)(1 - session->character), m_Registration.rank, &recreated));
    MUST(M_Table((CHARACTER)(1 - session->character)));
    MUST(
        Saves_LoadSection(session->character, m_Registration.rank, &recreated));
    if (session->options.turbo || m_Registration.rank == 4) {
        m_Registration.place = Saves_InsertScore(
            session->score, session->stage, session->end_sequence);
    }
    MUST(M_Table(session->character));
    if (!session->options.turbo && m_Registration.rank != 4) {
        const FONTS_TEXT *const text = &m_Registration.assets->slow_notice;
        Draw_Text(text->glyphs, text->count, 124, 196, 9, 2, 16);
        Draw_Text(text->glyphs, text->count, 120, 192, 2, 2, 16);
    }
    if (session->end_sequence == END_SEQUENCE_GOOD
        || session->end_sequence == END_SEQUENCE_EXTRA
        || m_Registration.rank == 0) {
        Saves_MarkCleared(session->shot);
    }
    Audio_StopSong();
    MUST(Audio_LoadSong("name"));
    Audio_StartSong();
    Palette_BeginFade(
        &m_Registration.fade, m_Registration.clock, PALETTE_BLACK_IN, 2);
    m_Registration.phase = REGISTRATION_FADE_IN;
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_IsReady(&m_Registration.wait, m_Registration.clock)) {
            return OK;
        }
        m_Registration.wait.kind = WAIT_READY;
        switch (m_Registration.phase) {
        case REGISTRATION_START:
            MUST(M_Start());
            break;
        case REGISTRATION_FADE_IN:
            if (!Palette_UpdateFade(
                    &m_Registration.fade, m_Registration.clock)) {
                return OK;
            }
            if (m_Registration.place == HIGH_SCORES_NO_ENTRY) {
                MUST(Saves_SaveSection());
                m_Registration.phase = REGISTRATION_RELEASE_POLL;
            } else {
                for (int16_t row = 0; row < 3; row++) {
                    for (int16_t column = 0; column < 17; column++) {
                        Text_PutGaiji(
                            column * 2 + 23, row + 18,
                            m_Alphabet[row * 17 + column], TEXT_WHITE);
                    }
                }
                M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
                Input_Reset(m_Registration.input, sample);
                m_Registration.input_lock = 1;
                m_Registration.phase = REGISTRATION_EDIT;
            }
            break;
        case REGISTRATION_EDIT:
            MUST(M_Edit(sample));
            if (m_Registration.phase == REGISTRATION_EDIT) {
                return OK;
            }
            break;
        case REGISTRATION_RELEASE_POLL:
        case REGISTRATION_PRESS_POLL:
            Input_Reset(m_Registration.input, sample);
            m_Registration.phase =
                m_Registration.phase == REGISTRATION_RELEASE_POLL
                ? REGISTRATION_RELEASE_SENSE
                : REGISTRATION_PRESS_SENSE;
            Wait_Delay(&m_Registration.wait, m_Registration.clock, 1);
            return OK;
        case REGISTRATION_RELEASE_SENSE:
            Input_Accumulate(m_Registration.input, sample);
            m_Registration.phase = m_Registration.input->actions == 0
                ? REGISTRATION_PRESS_POLL
                : REGISTRATION_RELEASE_POLL;
            break;
        case REGISTRATION_PRESS_SENSE:
            Input_Accumulate(m_Registration.input, sample);
            if (m_Registration.input->actions == 0) {
                m_Registration.phase = REGISTRATION_PRESS_POLL;
            } else {
                M_Exit();
            }
            break;
        case REGISTRATION_FADE_OUT:
            if (!Palette_UpdateFade(
                    &m_Registration.fade, m_Registration.clock)) {
                return OK;
            }
            m_Registration.phase = REGISTRATION_COMPLETE;
            break;
        case REGISTRATION_COMPLETE:
            return OK;
        }
    }
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, REGISTRATION_ASSETS *const out)
{
    MUST(Pictures_Load(files, "op/HI01.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != VIDEO_WIDTH
            || out->background.height != VIDEO_HEIGHT,
        "Registration background must be 640 by 400");
    READER reader;
    MUST(Vfs_Open(files, "op/SCNUM2.BFT", VFS_STREAM, &reader));
    const RESULT status = Bfnt_Load(&reader, allocator, &out->numerals);
    Reader_Close(&reader);
    MUST(status);
    FAIL_IF(
        out->numerals.width != 16 || out->numerals.height != 16
            || out->numerals.count != 20 || out->numerals.bits_per_pixel != 4,
        "Registration numerals must contain twenty 16 by 16 color images");
    return Fonts_LoadText(
        font, "スローモードでのプレイでは、スコアは記録されません", allocator,
        &out->slow_notice);
}

RESULT Registration_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, REGISTRATION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT status = M_Load(files, font, allocator, out);
    if (!IS_OK(status)) {
        Registration_Free(out, allocator);
    }
    return status;
}

void Registration_Free(
    REGISTRATION_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Registration.assets != assets);
    Pictures_Free(&assets->background, allocator);
    if (assets->numerals.pixels != nullptr) {
        Allocator_Free(
            allocator, (void *)assets->numerals.pixels,
            (size_t)assets->numerals.width * assets->numerals.height
                * assets->numerals.count);
    }
    Fonts_FreeText(&assets->slow_notice, allocator);
    memset(assets, 0, sizeof(*assets));
}

void Registration_Begin(
    const REGISTRATION_ASSETS *const assets, const SESSION *const session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Registration.assets == nullptr);
    ASSERT(session->program == PROGRAM_ENDING);
    memset(&m_Registration, 0, sizeof(m_Registration));
    m_Registration.assets = assets;
    m_Registration.session = session;
    m_Registration.gaiji = gaiji;
    m_Registration.clock = clock;
    m_Registration.input = input;
    m_Registration.place = HIGH_SCORES_NO_ENTRY;
    m_Registration.rank =
        session->stage == STAGE_EXTRA ? 4 : (uint8_t)session->options.rank;
}

RESULT Registration_Update(
    const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Registration.assets != nullptr);
    *complete = false;
    FAIL_IF(m_Registration.failed, "Registration requires End after failure");
    const RESULT status = M_Update(sample);
    m_Registration.failed = !IS_OK(status);
    *complete = m_Registration.phase == REGISTRATION_COMPLETE;
    return status;
}

void Registration_End(void)
{
    memset(&m_Registration, 0, sizeof(m_Registration));
}
