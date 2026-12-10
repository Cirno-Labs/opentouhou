#include "th05/scenes/all_cast.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

// The roll draws to the hidden page and flips every two frames; a step
// is one such flip. Measures come from EXED, or from every 22 steps
// without music.
#define AC_PICTURE_LEFT 160
#define AC_PICTURE_TOP 100
#define AC_LINE_LEFT 64
#define AC_LINE_SPACING 32
#define AC_LINE_COLOR 15
#define AC_BLACK 14
#define AC_STEP_FRAMES 2
#define AC_STEPS_PER_MEASURE 22
#define AC_PICTURE_STEPS 10
#define AC_LINE_STEPS 10

typedef enum {
    AC_INTRO,
    AC_FADE,
    AC_PICTURE,
    AC_LINE_WAIT,
    AC_LINE,
    AC_HOLD,
    AC_LAST,
    AC_FADE_OUT,
    AC_COMPLETE,
} AC_PHASE;

static const uint8_t m_Lines[ALL_CAST_SCREENS] = { 1, 2, 6, 10, 9, 12, 7 };

static const uint8_t m_Quarters[CHARACTER_COUNT][ALL_CAST_SCREENS] = {
    { 1, 0, 1, 3, 0, 0, 0 },
    { 1, 0, 1, 2, 1, 1, 1 },
    { 1, 2, 0, 1, 0, 2, 2 },
    { 1, 0, 0, 2, 0, 3, 3 },
};

static const uint16_t m_Masks[4][4] = {
    { 0x0000, 0x1111, 0x0000, 0x4444 },
    { 0x8888, 0x1111, 0x2222, 0x4444 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static struct {
    const ALL_CAST_ASSETS *assets;
    WAIT wait;
    FADE fade;
    CHARACTER character;
    AC_PHASE phase;
    uint16_t steps;
    int16_t measure;
    int16_t target;
    uint8_t screen;
    uint8_t line;
    uint8_t line_on_screen;
    uint8_t step;
    uint8_t shown;
    bool flip;
} m_AllCast;

// Puts a quarter of the screen's picture on the accessed page through mask
// cel 0..3, or whole with mask 4.
static void M_PutQuarter(const uint8_t mask)
{
    const uint8_t screen = m_AllCast.screen;
    const PI_IMAGE *const picture =
        m_AllCast.assets->screens[m_AllCast.character][screen];
    const uint8_t quarter = m_Quarters[m_AllCast.character][screen];
    const uint32_t sx = (quarter & 1) != 0 ? 320 : 0;
    const uint32_t sy = (quarter & 2) != 0 ? 200 : 0;
    for (uint32_t row = 0; row < 200; row++) {
        const uint8_t bits = mask < 4 ? (uint8_t)m_Masks[mask][row & 3] : 0xff;
        for (uint32_t x = 0; x < 320; x++) {
            if ((bits & (0x80u >> (x & 7))) == 0) {
                continue;
            }
            const uint8_t pixel = picture->pixels[(sy + row) * 640 + sx + x];
            const uint32_t offset =
                (AC_PICTURE_TOP + row) * VIDEO_WIDTH + AC_PICTURE_LEFT + x;
            Video_WritePixel(offset, 0, pixel);
        }
    }
}

static void M_ClearPages(void)
{
    const CLIP clip = { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT };
    Video_AccessPage(1);
    Draw_BoxFill(&clip, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, AC_BLACK);
    Video_AccessPage(0);
    Draw_BoxFill(&clip, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, AC_BLACK);
}

// Ends a step: the hidden page shows after two frames.
static void M_Step(void)
{
    Wait_Delay(&m_AllCast.wait, AC_STEP_FRAMES);
    m_AllCast.flip = true;
}

static void M_Flip(void)
{
    m_AllCast.flip = false;
    Video_AccessPage(m_AllCast.shown);
    m_AllCast.shown = 1 - m_AllCast.shown;
    Video_ShowPage(m_AllCast.shown);
    m_AllCast.steps++;
    if (Audio_IsMusicOn()) {
        m_AllCast.measure = (int16_t)Audio_GetSongMeasure();
    } else {
        m_AllCast.measure = (int16_t)(m_AllCast.steps / AC_STEPS_PER_MEASURE);
    }
}

static bool M_Reached(void)
{
    return m_AllCast.measure >= m_AllCast.target;
}

// Draws the step-th of a line's ten steps: four fading masks and the bold
// line, each on both pages.
static void M_DrawLine(void)
{
    const uint8_t effect = m_AllCast.step < 8 ? 7 - m_AllCast.step / 2 : 2;
    const int16_t count = m_Lines[m_AllCast.screen - 1];
    const int16_t top = 192 - (count - 1) * (AC_LINE_SPACING / 2)
        + m_AllCast.line_on_screen * AC_LINE_SPACING;
    const FONTS_TEXT *const text = &m_AllCast.assets->lines[m_AllCast.line];
    Draw_Text(
        text->glyphs, (size_t)text->count, AC_LINE_LEFT, top, AC_LINE_COLOR,
        effect, 16, g_Session->options.fix_bold_text);
}

// Counts the finished line; returns whether it was the screen's last.
static bool M_NextLine(void)
{
    m_AllCast.line++;
    m_AllCast.line_on_screen++;
    if (m_AllCast.line_on_screen < m_Lines[m_AllCast.screen - 1]) {
        return false;
    }
    m_AllCast.line_on_screen = 0;
    return true;
}

static void M_Update(void)
{
    while (true) {
        if (!Wait_Ready(&m_AllCast.wait)) {
            return;
        }
        if (m_AllCast.flip) {
            M_Flip();
        }
        switch (m_AllCast.phase) {
        case AC_INTRO:
            if (!M_Reached()) {
                M_Step();
                break;
            }
            Palette_SetTone(100);
            Fade_Begin(&m_AllCast.fade, PALETTE_FADE_TO_BLACK, 2);
            m_AllCast.phase = AC_FADE;
            break;
        case AC_FADE:
            if (!Fade_Update(&m_AllCast.fade)) {
                return;
            }
            M_ClearPages();
            m_AllCast.step = 0;
            m_AllCast.phase = AC_PICTURE;
            M_Step();
            break;
        case AC_PICTURE:
            if (m_AllCast.step == 0) {
                Palette_SetTone(100);
                Palette_Import(
                    m_AllCast.assets
                        ->screens[m_AllCast.character][m_AllCast.screen]
                        ->palette);
                Palette_Show();
            }
            if (m_AllCast.step < 8) {
                M_PutQuarter(m_AllCast.step / 4);
            } else {
                M_PutQuarter(4);
            }
            m_AllCast.step++;
            if (m_AllCast.step < AC_PICTURE_STEPS) {
                M_Step();
                break;
            }
            m_AllCast.screen++;
            m_AllCast.target += 2;
            m_AllCast.phase = AC_LINE_WAIT;
            M_Step();
            break;
        case AC_LINE_WAIT:
            if (!M_Reached()) {
                M_Step();
                break;
            }
            m_AllCast.step = 0;
            m_AllCast.phase = AC_LINE;
            break;
        case AC_LINE:
            if (m_AllCast.step < AC_LINE_STEPS) {
                M_DrawLine();
                m_AllCast.step++;
                M_Step();
                break;
            }
            if (!M_NextLine()) {
                m_AllCast.target += 2;
                m_AllCast.phase = AC_LINE_WAIT;
                break;
            }
            m_AllCast.target += 30;
            m_AllCast.phase = AC_HOLD;
            break;
        case AC_HOLD:
            if (!M_Reached()) {
                M_Step();
                break;
            }
            if (m_AllCast.screen < ALL_CAST_SCREENS) {
                Fade_Begin(&m_AllCast.fade, PALETTE_FADE_TO_BLACK, 2);
                m_AllCast.phase = AC_FADE;
                break;
            }
            m_AllCast.target += 16;
            m_AllCast.phase = AC_LAST;
            break;
        case AC_LAST:
            if (!M_Reached()) {
                M_Step();
                break;
            }
            Fade_Begin(&m_AllCast.fade, PALETTE_FADE_TO_BLACK, 4);
            m_AllCast.phase = AC_FADE_OUT;
            break;
        case AC_FADE_OUT:
            if (!Fade_Update(&m_AllCast.fade)) {
                return;
            }
            Video_AccessPage(0);
            Video_ShowPage(0);
            m_AllCast.phase = AC_COMPLETE;
            break;
        case AC_COMPLETE:
            return;
        }
    }
}

static void M_SceneUpdate(void)
{
    if (m_AllCast.phase == AC_COMPLETE) {
        return;
    }
    M_Update();
    if (m_AllCast.phase == AC_COMPLETE) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    const SESSION *const session = g_Session;
    ASSERT(session->character < CHARACTER_COUNT);
    memset(&m_AllCast, 0, sizeof(m_AllCast));
    m_AllCast.assets = &g_Assets->all_cast;
    m_AllCast.character = session->character;
    Palette_SetTone(0);
    M_ClearPages();
    Palette_Import(m_AllCast.assets->screens[session->character][0]->palette);
    Palette_Show();
    Audio_StopSong();
    Audio_LoadSong(MUSIC_EXED);
    Audio_StartSong();
    m_AllCast.target = 2;
    M_Step();
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    memset(&m_AllCast, 0, sizeof(m_AllCast));
}

const SCENE_STRATEGY g_SceneAllCast = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
