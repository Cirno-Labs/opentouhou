#include "th02/screens/pause.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    PAUSE_SHOW,
    PAUSE_READ,
    PAUSE_DONE,
} PAUSE_PHASE;

typedef struct {
    const PAUSE_ASSETS *assets;
    uint16_t frame;
    uint16_t keys;
    uint8_t state;
    uint8_t selected;
    uint8_t first_color;
    uint8_t second_color;
    PAUSE_PHASE phase;
    PAUSE_RESULT result;
} PAUSE;

typedef enum {
    PAUSE_RESUME_TEXT,
    PAUSE_QUIT_TEXT,
    PAUSE_PROMPT,
    PAUSE_NO_TEXT,
    PAUSE_YES_TEXT,
    PAUSE_HEADING,
    PAUSE_BLANK,
} PAUSE_DRAW_KIND;

static PAUSE m_Pause;

static const uint8_t m_Heading[] = {
    0xb9, 0xaa, 0xbe, 0xbc, 0xae, 0xcf, 0xb7, 0xae, 0xb6, 0xbe, 0,
};

static const uint8_t m_Blank[] = {
    0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0xcf, 0,
};

static void M_DrawRender(
    const PAUSE_ASSETS *const assets, const PAUSE_DRAW_KIND kind,
    const uint16_t x, const uint16_t y, const uint16_t attribute)
{
    ASSERT(kind >= PAUSE_RESUME_TEXT && kind <= PAUSE_BLANK);
    if (kind < PAUSE_HEADING) {
        Text_PutText(x, y, &assets->labels[kind], UINT16_MAX, attribute);
    } else {
        Text_PutGaijiString(
            x, y, kind == PAUSE_HEADING ? m_Heading : m_Blank, attribute);
    }
}

static void M_Draw(
    const PAUSE_DRAW_KIND kind, const uint16_t x, const uint16_t y,
    const uint16_t attribute)
{
    if (m_Pause.assets != nullptr) {
        M_DrawRender(m_Pause.assets, kind, x, y, attribute);
    }
}

static void M_Tone(const int16_t tone)
{
    if (m_Pause.assets != nullptr) {
        Palette_SetTone(tone);
    }
}

static void M_Flip(void)
{
    m_Pause.selected = 1 - m_Pause.selected;
    m_Pause.first_color =
        m_Pause.selected == 0 ? (TRAM_WHITE | TRAM_UNDERLINE) : TRAM_MAGENTA;
    m_Pause.second_color =
        m_Pause.selected == 0 ? TRAM_MAGENTA : (TRAM_WHITE | TRAM_UNDERLINE);
}

static void M_Choices(void)
{
    M_Draw(PAUSE_RESUME_TEXT, 23, 15, TRAM_WHITE | TRAM_UNDERLINE);
    M_Draw(PAUSE_QUIT_TEXT, 23, 16, TRAM_MAGENTA);
}

static void M_ClearPrompt(void)
{
    for (uint16_t y = 14; y <= 16; y++) {
        M_Draw(PAUSE_BLANK, 17, y, TRAM_WHITE);
    }
}

static PAUSE_RESULT M_Complete(const PAUSE_RESULT result)
{
    m_Pause.phase = PAUSE_DONE;
    m_Pause.result = result;
    return result;
}

static PAUSE_RESULT M_Update(const uint16_t keys)
{
    if (m_Pause.phase == PAUSE_DONE) {
        return m_Pause.result;
    }
    if (m_Pause.phase == PAUSE_SHOW) {
        M_Draw(
            (m_Pause.frame & 63u) < 50 ? PAUSE_HEADING : PAUSE_BLANK, 18, 12,
            0xe1);
        m_Pause.phase = PAUSE_READ;
        return PAUSE_INPUT;
    }
    m_Pause.keys = keys;
    m_Pause.frame++;
    if (m_Pause.state == 0 && keys == 0) {
        m_Pause.state = 1;
    }
    if (m_Pause.state == 1) {
        if ((keys & (GAME_KEY_UP | GAME_KEY_DOWN)) != 0) {
            M_Flip();
            M_Draw(PAUSE_RESUME_TEXT, 23, 15, m_Pause.first_color);
            M_Draw(PAUSE_QUIT_TEXT, 23, 16, m_Pause.second_color);
            m_Pause.state = 0;
        }
        if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
            if (m_Pause.selected == 0) {
                m_Pause.state = 2;
            } else {
                M_Draw(PAUSE_PROMPT, 17, 14, TRAM_WHITE | TRAM_BLINK);
                M_Draw(PAUSE_NO_TEXT, 17, 15, TRAM_WHITE);
                M_Draw(PAUSE_YES_TEXT, 17, 16, TRAM_MAGENTA);
                m_Pause.state = 3;
                m_Pause.selected = 0;
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Pause.state = 2;
        }
    } else if (m_Pause.state == 2) {
        if (keys == 0) {
            M_Tone(100);
            m_Pause.keys = 0;
            M_Draw(PAUSE_BLANK, 18, 12, TRAM_WHITE);
            M_ClearPrompt();
            return M_Complete(PAUSE_RESUME);
        }
    } else if (m_Pause.state == 3) {
        if (keys == 0) {
            m_Pause.state++;
        }
    } else if (m_Pause.state == 4) {
        if ((keys & (GAME_KEY_UP | GAME_KEY_DOWN)) != 0) {
            M_Flip();
            M_Draw(PAUSE_NO_TEXT, 17, 15, m_Pause.first_color);
            M_Draw(PAUSE_YES_TEXT, 17, 16, m_Pause.second_color);
            m_Pause.state = 3;
        }
        if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
            if (m_Pause.selected == 0) {
                M_ClearPrompt();
                M_Choices();
                m_Pause.state = 0;
            } else {
                return M_Complete(PAUSE_QUIT);
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Pause.state = 2;
        }
    }
    m_Pause.phase = PAUSE_SHOW;
    return PAUSE_FRAME;
}

void Pause_Init(void)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
}

void Pause_Begin(const PAUSE_ASSETS *const assets, const uint16_t keys)
{
    m_Pause.assets = assets;
    m_Pause.keys = keys;
    m_Pause.frame = 0;
    m_Pause.state = 0;
    m_Pause.phase = PAUSE_SHOW;
    m_Pause.result = PAUSE_FRAME;
    M_Choices();
    M_Tone(70);
}

PAUSE_EVENTS Pause_Update(const uint16_t keys)
{
    const PAUSE_RESULT result = M_Update(keys);
    return (PAUSE_EVENTS) { .result = result, .keys = m_Pause.keys };
}
