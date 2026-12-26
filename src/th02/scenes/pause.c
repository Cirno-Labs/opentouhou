#include "th02/scenes/pause.h"

#include "th02/assets/state.h"
#include "th02/display/text.h"
#include "th02/gameplay.h"
#include "th02/input.h"
#include "th02/stage.h"
#include "th02/strings.h"
#include "th02/wait.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"

#include <string.h>

// The original draws the heading from column 18 of row 12 and erases it
// with m_Blank, columns 18 to 39. The port centres the heading on column 28
// and also erases the cells of a longer translated heading.
#define M_HEADING_CENTRE 28
#define M_HEADING_ROW 12
#define M_HEADING_BLANK_LEFT 18
#define M_HEADING_BLANK_RIGHT 40

typedef enum {
    PAUSE_INPUT,
    PAUSE_FRAME,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

typedef enum {
    PAUSE_SHOW,
    PAUSE_READ,
} PAUSE_PHASE;

typedef struct {
    uint16_t frame;
    uint16_t keys;
    uint8_t state;
    uint8_t selected;
    uint8_t first_color;
    uint8_t second_color;
    PAUSE_PHASE phase;
} PAUSE;

typedef enum {
    PAUSE_RESUME_TEXT,
    PAUSE_QUIT_TEXT,
    PAUSE_PROMPT,
    PAUSE_NO_TEXT,
    PAUSE_YES_TEXT,
    PAUSE_BLANK,
} PAUSE_DRAW_KIND;

static PAUSE m_Pause;

static const char m_Blank[] = "           ";

static void M_Draw(
    const PAUSE_DRAW_KIND kind, const uint16_t x, const uint16_t y,
    const uint16_t attribute)
{
    const PAUSE_ASSETS *const assets = &g_Assets->gameplay.pause;
    ASSERT(kind >= PAUSE_RESUME_TEXT && kind <= PAUSE_BLANK);
    if (kind < PAUSE_BLANK) {
        Text_PutText(x, y, &assets->labels[kind], UINT16_MAX, attribute);
    } else {
        Text_PutLabel(x, y, m_Blank, attribute);
    }
}

static void M_DrawHeading(const bool shown, const uint16_t attribute)
{
    const char *const heading = g_Strings[STRING_PAUSE_TITLE];
    const uint16_t cells = Text_MeasureLabel(heading);
    const uint16_t left = M_HEADING_CENTRE - MIN(cells / 2, M_HEADING_CENTRE);
    if (shown) {
        Text_PutLabel(left, M_HEADING_ROW, heading, attribute);
        return;
    }
    const uint16_t right = MAX(M_HEADING_BLANK_RIGHT, left + cells);
    for (uint16_t x = MIN(left, M_HEADING_BLANK_LEFT); x < right; x += 2) {
        Text_PutLabel(x, M_HEADING_ROW, " ", attribute);
    }
}

static void M_Flip(void)
{
    m_Pause.selected = 1 - m_Pause.selected;
    m_Pause.first_color =
        m_Pause.selected == 0 ? (TEXT_WHITE | TEXT_UNDERLINE) : TEXT_MAGENTA;
    m_Pause.second_color =
        m_Pause.selected == 0 ? TEXT_MAGENTA : (TEXT_WHITE | TEXT_UNDERLINE);
}

static void M_Choices(void)
{
    M_Draw(PAUSE_RESUME_TEXT, 23, 15, TEXT_WHITE | TEXT_UNDERLINE);
    M_Draw(PAUSE_QUIT_TEXT, 23, 16, TEXT_MAGENTA);
}

static void M_ClearPrompt(void)
{
    for (uint16_t y = 14; y <= 16; y++) {
        M_Draw(PAUSE_BLANK, 17, y, TEXT_WHITE);
    }
}

static PAUSE_RESULT M_Step(const uint16_t keys)
{
    if (m_Pause.phase == PAUSE_SHOW) {
        M_DrawHeading((m_Pause.frame & 63u) < 50, 0xe1);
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
                M_Draw(PAUSE_PROMPT, 17, 14, TEXT_WHITE | TEXT_BLINK);
                M_Draw(PAUSE_NO_TEXT, 17, 15, TEXT_WHITE);
                M_Draw(PAUSE_YES_TEXT, 17, 16, TEXT_MAGENTA);
                m_Pause.state = 3;
                m_Pause.selected = 0;
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Pause.state = 2;
        }
    } else if (m_Pause.state == 2) {
        if (keys == 0) {
            Palette_SetTone(100);
            m_Pause.keys = 0;
            M_DrawHeading(false, TEXT_WHITE);
            M_ClearPrompt();
            return PAUSE_RESUME;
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
                return PAUSE_QUIT;
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Pause.state = 2;
        }
    }
    m_Pause.phase = PAUSE_SHOW;
    return PAUSE_FRAME;
}

static void M_Run(uint16_t pause_keys)
{
    const uint16_t keys = Input_Sense(g_InputSample);
    while (true) {
        const PAUSE_RESULT result = M_Step(pause_keys);
        if (result == PAUSE_FRAME) {
            Wait_ResetFrame();
            return;
        }
        if (result != PAUSE_INPUT) {
            Gameplay_Resume(result == PAUSE_QUIT, m_Pause.keys);
            Scene_Notify(
                result == PAUSE_QUIT //
                    ? SCENE_EVENT_ABORT_GAME
                    : SCENE_EVENT_RESUME_GAME);
            return;
        }
        pause_keys = keys;
    }
}

static RESULT M_Begin(SCENE)
{
    m_Pause.keys = g_Stage->world.keys;
    m_Pause.frame = 0;
    m_Pause.state = 0;
    m_Pause.phase = PAUSE_SHOW;
    M_Choices();
    Palette_SetTone(70);
    M_Run(0);
    return OK;
}

static void M_Update(void)
{
    if (Wait_Frames() >= 1) {
        M_Run(0);
    }
}

void Pause_Init(void)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
};
