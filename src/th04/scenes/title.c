#include "th04/scenes/title.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/scenes/main_menu.h"
#include "th04/session.h"
#include "th04/settings.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    REVEAL_FADE,
    REVEAL_SLIDE,
    REVEAL_MONOCHROME,
    REVEAL_COLOR,
    REVEAL_COMPLETE,
} REVEAL_PHASE;

typedef enum {
    TITLE_REVEAL,
    TITLE_MENU,
    TITLE_WAIT,
    TITLE_FOREIGN,
    TITLE_DEMO_FADE,
    TITLE_DEMO_HANDOFF,
    TITLE_EXIT,
    TITLE_FAILED,
} TITLE_PHASE;

static const CLIP m_Screen = {
    .left = 0,
    .top = 0,
    .right = VIDEO_WIDTH - 1,
    .bottom = VIDEO_HEIGHT - 1,
};

static struct {
    const TITLE_ASSETS *assets;
    FADE fade;
    WAIT wait;
    REVEAL_PHASE reveal;
    TITLE_PHASE phase;
    WAIT menu_wait;
    FADE demo_fade;
    SCENE foreign; // the screen the menu opened over the title
    int16_t idle;
    bool quit;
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
    Wait_Delay(&m_Title.wait, 1);
}

static void M_Monochrome(void)
{
    Palette_SetColor(0, m_Title.white, m_Title.white, m_Title.white);
    Palette_Show();
    Wait_Delay(&m_Title.wait, 1);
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
    Wait_Delay(&m_Title.wait, 1);
}

static RESULT M_Flash(void)
{
    Palette_SetTone(200);
    Video_ShowPage(0);
    Video_AccessPage(0);
    if (!m_Title.demo) {
        const RESULT song = Audio_LoadSong(MUSIC_OP);
        if (!IS_OK(song)) {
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
    m_Title.reveal = REVEAL_MONOCHROME;
    M_Monochrome();
    return OK;
}

static RESULT M_Reveal(bool *const complete)
{
    *complete = false;
    if (m_Title.reveal == REVEAL_FADE) {
        if (!Fade_Update(&m_Title.fade)) {
            return OK;
        }
        Video_ShowPage(0);
        Video_AccessPage(1);
        m_Title.reveal = REVEAL_SLIDE;
        M_Slide();
    } else if (m_Title.reveal != REVEAL_COMPLETE && Wait_Ready(&m_Title.wait)) {
        m_Title.frame++;
        switch (m_Title.reveal) {
        case REVEAL_SLIDE:
            if (m_Title.frame < 28) {
                M_Slide();
            } else {
                MUST(M_Flash());
            }
            break;
        case REVEAL_MONOCHROME:
            m_Title.white = (uint8_t)(m_Title.white - 16);
            if (m_Title.frame < 15) {
                M_Monochrome();
            } else {
                m_Title.frame = 0;
                m_Title.white = 252;
                m_Title.reveal = REVEAL_COLOR;
                M_Color();
            }
            break;
        case REVEAL_COLOR:
            m_Title.white = (uint8_t)(m_Title.white - 4);
            if (m_Title.frame < 63) {
                M_Color();
            } else {
                Palette_Import(m_Title.assets->background.palette);
                Palette_Show();
                m_Title.reveal = REVEAL_COMPLETE;
            }
            break;
        default:
            ASSERT(false);
        }
    }
    *complete = m_Title.reveal == REVEAL_COMPLETE;
    return OK;
}

static void M_ActivateBank(const BFNT *const bank)
{
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
}

static void M_OpenMenu(void)
{
    const OPENING_ASSETS *const assets = &g_Assets->opening;
    HighScores_ReadClearData();
    M_ActivateBank(&assets->score_numerals);
    M_ActivateBank(&assets->score_labels);
    MainMenu_Begin(
        &assets->menu, &assets->title.background,
        g_HighScores->extra_unlocked != 0);
    m_Title.phase = TITLE_MENU;
}

static RESULT M_Menu(void)
{
    MAIN_MENU_EVENTS events;
    const RESULT result = MainMenu_Update(g_Input->actions, &events);
    Settings_Set(&g_Session->options);
    MUST(result);
    if (events.action != MAIN_MENU_NONE) {
        m_Title.phase = TITLE_FOREIGN;
        switch (events.action) {
        case MAIN_MENU_GAME:
        case MAIN_MENU_EXTRA:
            Session_PrepareSelection(events.action == MAIN_MENU_EXTRA);
            m_Title.foreign = SCENE_SELECT;
            Scene_Notify(SCENE_EVENT_OPEN_SELECT);
            break;
        case MAIN_MENU_SCORES:
            m_Title.foreign = SCENE_HIGH_SCORES;
            Scene_Notify(SCENE_EVENT_OPEN_HIGH_SCORES);
            break;
        case MAIN_MENU_MUSIC:
            m_Title.foreign = SCENE_MUSIC_ROOM;
            Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
            break;
        case MAIN_MENU_NONE:
            break;
        }
        // A screen that closes at once leaves the title on top again.
        if (!Scene_IsOpen(m_Title.foreign)) {
            MainMenu_Return(g_Input->actions);
            return M_Menu();
        }
        return OK;
    }
    if (events.main_iteration && m_Title.idle >= 640) {
        Session_PrepareDemo();
        Fade_Begin(&m_Title.demo_fade, PALETTE_FADE_TO_BLACK, 1);
        m_Title.phase = TITLE_DEMO_FADE;
        return OK;
    }
    m_Title.idle =
        g_Input->actions == 0 ? Math16_Wrap((int32_t)m_Title.idle + 1) : 0;
    Session_AdvanceMenuSeed();
    m_Title.quit = events.quit;
    Wait_Delay(&m_Title.menu_wait, 1);
    m_Title.phase = TITLE_WAIT;
    return OK;
}

// Drains ready work at the last serviced sound/VSync time. Samples only at
// original input requests. Holds while a screen is pushed over it, and
// resumes the menu on the shared latch that screen left, without another
// reset or sample.
static RESULT M_Run(const INPUT_SAMPLE *const sample)
{
    while (true) {
        switch (m_Title.phase) {
        case TITLE_REVEAL: {
            bool complete = false;
            MUST(M_Reveal(&complete));
            if (!complete) {
                return OK;
            }
            M_OpenMenu();
            break;
        }
        case TITLE_MENU:
            Input_KeepSample(sample);
            return M_Menu();
        case TITLE_WAIT:
            if (!Wait_Ready(&m_Title.menu_wait)) {
                return OK;
            }
            m_Title.phase = m_Title.quit ? TITLE_EXIT : TITLE_MENU;
            break;
        case TITLE_FOREIGN:
            if (Scene_IsOpen(m_Title.foreign)) {
                return OK;
            }
            MainMenu_Return(g_Input->actions);
            return M_Menu();
        case TITLE_DEMO_FADE:
            if (Fade_Update(&m_Title.demo_fade)) {
                m_Title.phase = TITLE_DEMO_HANDOFF;
                Scene_Notify(SCENE_EVENT_START);
            }
            return OK;
        case TITLE_DEMO_HANDOFF:
            return OK;
        case TITLE_EXIT:
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return OK;
        case TITLE_FAILED:
            ASSERT(false);
        }
    }
}

static void M_Update(void)
{
    ASSERT(m_Title.assets != nullptr);
    if (m_Title.phase == TITLE_FAILED
        || !Result_Log(M_Run(g_InputSample), LOG_LEVEL_ERROR)) {
        m_Title.phase = TITLE_FAILED;
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const TITLE_ASSETS *const assets = &g_Assets->opening.title;
    const bool demo = g_Session->demo != 0;
    ASSERT(m_Title.assets == nullptr);
    memset(&m_Title, 0, sizeof(m_Title));
    m_Title.assets = assets;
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
    Fade_Begin(&m_Title.fade, PALETTE_FADE_FROM_BLACK, 4);
    M_Update();
    return OK;
}

static void M_End(const SCENE next)
{
    MainMenu_End();
    memset(&m_Title, 0, sizeof(m_Title));
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
