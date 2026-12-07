#include "th04/screens/title.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    TITLE_FADE,
    TITLE_SLIDE,
    TITLE_MONOCHROME,
    TITLE_COLOR,
    TITLE_COMPLETE,
    TITLE_FAILED,
} TITLE_PHASE;

static const char *const m_SlideNames[] = {
    "op/op5b.pi", "op/op4b.pi", "op/op3b.pi",
    "op/op2b.pi", "op/op1b.pi", "op/op0b.pi",
};

static const CLIP m_Screen = {
    .left = 0,
    .top = 0,
    .right = VIDEO_WIDTH - 1,
    .bottom = VIDEO_HEIGHT - 1,
};

static struct {
    const TITLE_ASSETS *assets;
    WAIT_CLOCK *clock;
    PALETTE_FADE fade;
    WAIT wait;
    TITLE_PHASE phase;
    uint8_t frame;
    uint8_t cel;
    uint8_t page;
    uint8_t white;
    bool demo;
} m_Title;

static void M_Slide(void)
{
    if (m_Title.frame % 4 == 0 && m_Title.cel < 6) {
        Draw_Picture(&m_Title.assets->slides[m_Title.cel++], 0, 38, UINT16_MAX);
        Video_AccessPage(m_Title.page);
        m_Title.page = 1 - m_Title.page;
        Video_ShowPage(m_Title.page);
    }
    Palette_SetTone(100 + m_Title.frame * 2);
    Wait_Delay(&m_Title.wait, m_Title.clock, 1);
}

static void M_Monochrome(void)
{
    Palette_SetColor(0, m_Title.white, m_Title.white, m_Title.white);
    Palette_Show();
    Wait_Delay(&m_Title.wait, m_Title.clock, 1);
}

static void M_Color(void)
{
    for (uint8_t color = 1; color < 16; color++) {
        const GFX_COLOR target = m_Title.assets->background.palette[color];
        const uint8_t red = target.red < g_Palette->colors[color][0]
            ? m_Title.white
            : g_Palette->colors[color][0];
        const uint8_t green = target.green < g_Palette->colors[color][1]
            ? m_Title.white
            : g_Palette->colors[color][1];
        const uint8_t blue = target.blue < g_Palette->colors[color][2]
            ? m_Title.white
            : g_Palette->colors[color][2];
        Palette_SetColor(color, red, green, blue);
    }
    Palette_Show();
    Wait_Delay(&m_Title.wait, m_Title.clock, 1);
}

static RESULT M_Flash(void)
{
    Palette_SetTone(200);
    Video_ShowPage(0);
    Video_AccessPage(0);
    if (!m_Title.demo) {
        const RESULT song = Audio_LoadSong("op");
        if (!IS_OK(song)) {
            m_Title.phase = TITLE_FAILED;
            return song;
        }
        Audio_StartSong();
    }
    Video_AccessPage(1);
    Palette_Import(m_Title.assets->background.palette);
    Palette_Show();
    Draw_Picture(&m_Title.assets->background, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    for (uint8_t color = 0; color < 16; color++) {
        Palette_SetColor(color, 255, 255, 255);
    }
    Palette_Show();
    Palette_SetTone(100);
    m_Title.frame = 0;
    m_Title.white = 240;
    m_Title.phase = TITLE_MONOCHROME;
    M_Monochrome();
    return OK;
}

RESULT Title_Load(
    VFS *const files, const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    TITLE_ASSETS assets = {};
    for (size_t i = 0; i < ARRAY_SIZE(m_SlideNames); i++) {
        MUST(Pictures_Load(
            files, m_SlideNames[i], allocator, &assets.slides[i]));
        FAIL_IF(
            assets.slides[i].width != VIDEO_WIDTH
                || assets.slides[i].height != 108,
            "Title slide must be 640 by 108: %s", m_SlideNames[i]);
    }
    MUST(Pictures_Load(files, "op/op1.pi", allocator, &assets.background));
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Title background must be 640 by 400");
    *out = assets;
    return OK;
}

void Title_Begin(
    const TITLE_ASSETS *const assets, WAIT_CLOCK *const clock, const bool demo)
{
    ASSERT(m_Title.assets == nullptr);
    memset(&m_Title, 0, sizeof(m_Title));
    m_Title.assets = assets;
    m_Title.clock = clock;
    m_Title.demo = demo;
    if (!demo) {
        Audio_StopSong();
    }
    Palette_SetTone(0);
    Video_AccessPage(1);
    Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 15);
    Video_CopyPage(0);
    Palette_Import(assets->slides[0].palette);
    Palette_Show();
    Palette_BeginFade(&m_Title.fade, clock, PALETTE_BLACK_IN, 4);
}

RESULT Title_Update(bool *const complete)
{
    ASSERT(m_Title.assets != nullptr);
    *complete = false;
    FAIL_IF(
        m_Title.phase == TITLE_FAILED,
        "Title requires End after a failed song load");
    if (m_Title.phase == TITLE_FADE) {
        if (!Palette_UpdateFade(&m_Title.fade, m_Title.clock)) {
            return OK;
        }
        Video_ShowPage(0);
        Video_AccessPage(1);
        m_Title.phase = TITLE_SLIDE;
        M_Slide();
    } else if (
        m_Title.phase != TITLE_COMPLETE
        && Wait_IsReady(&m_Title.wait, m_Title.clock)) {
        m_Title.frame++;
        switch (m_Title.phase) {
        case TITLE_SLIDE:
            if (m_Title.frame < 28) {
                M_Slide();
            } else {
                MUST(M_Flash());
            }
            break;
        case TITLE_MONOCHROME:
            m_Title.white = (uint8_t)(m_Title.white - 16);
            if (m_Title.frame < 15) {
                M_Monochrome();
            } else {
                m_Title.frame = 0;
                m_Title.white = 252;
                m_Title.phase = TITLE_COLOR;
                M_Color();
            }
            break;
        case TITLE_COLOR:
            m_Title.white = (uint8_t)(m_Title.white - 4);
            if (m_Title.frame < 63) {
                M_Color();
            } else {
                Palette_Import(m_Title.assets->background.palette);
                Palette_Show();
                m_Title.phase = TITLE_COMPLETE;
            }
            break;
        default:
            ASSERT(false);
        }
    }
    *complete = m_Title.phase == TITLE_COMPLETE;
    return OK;
}

void Title_End(void)
{
    memset(&m_Title, 0, sizeof(m_Title));
}
