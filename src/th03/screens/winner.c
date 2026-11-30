#include "th03/screens/winner.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    WINNER_BLACK_IN,
    WINNER_FIRST_MEASURE,
    WINNER_LOGO,
    WINNER_SECOND_MEASURE,
    WINNER_FLASH,
    WINNER_WHITE_IN,
    WINNER_TEXT,
    WINNER_INPUT,
    WINNER_BLACK_OUT,
    WINNER_DONE,
} WINNER_PHASE;

typedef struct {
    const WINNER_ASSETS *assets;
    const SELECTION_ASSETS *portraits;
    WAIT_CLOCK *clock;
    WAIT wait;
    PALETTE_FADE fade;
    uint64_t edge;
    WINNER_PHASE phase;
    uint8_t character;
    uint8_t palette;
    uint8_t message;
    uint8_t cel;
    bool input_locked;
} WINNER;

static WINNER m_Winner;

static void M_Fade(
    const WINNER_PHASE phase, const PALETTE_FADE_KIND kind, const int16_t speed)
{
    m_Winner.phase = phase;
    m_Winner.edge = m_Winner.clock->edges;
    Palette_BeginFade(&m_Winner.fade, kind, speed);
}

static void M_Measure(
    const WINNER_PHASE phase, const uint16_t measure, const uint16_t fallback)
{
    m_Winner.phase = phase;
    Wait_Measure(
        &m_Winner.wait, m_Winner.clock, measure, Audio_MusicOn(), fallback);
}

void Winner_Begin(
    const WINNER_ASSETS *const assets, const SELECTION_ASSETS *const portraits,
    const SESSION *const session, const uint8_t played[2],
    WAIT_CLOCK *const clock)
{
    memset(&m_Winner, 0, sizeof(m_Winner));
    ASSERT(session->winner < 2);
    const int32_t character = Session_Character(played[session->winner]);
    const int32_t loser = Session_Character(played[session->winner ^ 1]);
    ASSERT(character >= 0 && loser >= 0);
    m_Winner.assets = assets;
    m_Winner.portraits = portraits;
    m_Winner.clock = clock;
    m_Winner.input_locked = session->options.fix_debouncing;
    m_Winner.character = (uint8_t)character;
    m_Winner.palette = (played[session->winner] - 1) & 1;
    m_Winner.message = session->winner == 0 && session->stage == 6 ? 9
        : session->winner == 0 && session->stage == 7              ? 10
                                                      : (uint8_t)loser;
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Video_AccessPage(1);
    Video_Clear();
    Video_AccessPage(0);
    Video_Clear();
    Video_ShowPage(0);
    Palette_Import(assets->palette[0]);
    Palette_SetTone(0);
    Palette_Show();
    Draw_Sprite(&assets->logo, 0, 352, 300, false, false);
    Audio_StartSong();
    M_Fade(WINNER_BLACK_IN, PALETTE_BLACK_IN, 2);
}

WINNER_EVENTS Winner_Update(const INPUT_FRAME *const input)
{
    WINNER_EVENTS events = {};
    while (true) {
        switch (m_Winner.phase) {
        case WINNER_BLACK_IN:
        case WINNER_WHITE_IN:
        case WINNER_BLACK_OUT:
            if (m_Winner.edge == m_Winner.clock->edges) {
                return events;
            }
            m_Winner.edge = m_Winner.clock->edges;
            if (!Palette_FadeVSync(&m_Winner.fade)) {
                return events;
            }
            if (m_Winner.phase == WINNER_BLACK_IN) {
                M_Measure(WINNER_FIRST_MEASURE, 6, 16);
            } else if (m_Winner.phase == WINNER_WHITE_IN) {
                m_Winner.phase = WINNER_TEXT;
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 8);
            } else {
                m_Winner.phase = WINNER_DONE;
            }
            break;
        case WINNER_FIRST_MEASURE:
        case WINNER_SECOND_MEASURE:
        case WINNER_FLASH:
            if (!Wait_Ready(
                    &m_Winner.wait, m_Winner.clock, false,
                    Audio_SongMeasure())) {
                return events;
            }
            if (m_Winner.phase == WINNER_FIRST_MEASURE) {
                m_Winner.cel = 1;
                Draw_Sprite(
                    &m_Winner.assets->logo, m_Winner.cel, 352, 300, false,
                    false);
                m_Winner.phase = WINNER_LOGO;
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 6);
            } else if (m_Winner.phase == WINNER_SECOND_MEASURE) {
                Palette_SetTone(200);
                Palette_Show();
                Draw_Sprite(
                    &m_Winner.portraits->portraits[m_Winner.character],
                    m_Winner.palette, 224, 64, false, false);
                Draw_Sprite(
                    &m_Winner.assets->final_logo, 0, 352, 300, false, false);
                Palette_Import(m_Winner.assets->palette[1]);
                Palette_Show();
                M_Measure(WINNER_FLASH, 11, 4);
            } else {
                M_Fade(WINNER_WHITE_IN, PALETTE_WHITE_IN, 1);
            }
            break;
        case WINNER_LOGO:
            if (!Wait_Ready(&m_Winner.wait, m_Winner.clock, false, 0)) {
                return events;
            }
            if (m_Winner.cel < 4) {
                m_Winner.cel++;
                Draw_Sprite(
                    &m_Winner.assets->logo, m_Winner.cel, 352, 300, false,
                    false);
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 6);
            } else {
                M_Measure(WINNER_SECOND_MEASURE, 10, 64);
            }
            break;
        case WINNER_TEXT:
            if (!Wait_Ready(&m_Winner.wait, m_Winner.clock, false, 0)) {
                return events;
            }
            for (size_t line = 0; line < 3; line++) {
                const FONTS_TEXT *const text =
                    &m_Winner.assets
                         ->messages[m_Winner.character][m_Winner.message][line];
                Draw_Text(
                    text->glyphs, text->count, 80, 272 + line * 16, 15 | 0x20);
            }
            m_Winner.phase = WINNER_INPUT;
            Wait_Cancel(&m_Winner.wait);
            events.caption_ready = true;
            return events;
        case WINNER_INPUT:
            if (!Wait_Ready(&m_Winner.wait, m_Winner.clock, false, 0)) {
                return events;
            }
            events.sensed = true;
            const bool pressed = (input->single | input->players[0]) != 0;
            m_Winner.input_locked &= pressed;
            if (pressed && !m_Winner.input_locked) {
                M_Fade(WINNER_BLACK_OUT, PALETTE_BLACK_OUT, 1);
            } else {
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 1);
            }
            return events;
        case WINNER_DONE:
            events.complete = true;
            return events;
        }
    }
}
