#include "th01/scenes/logo.h"

#include "th01/assets/state.h"
#include "th01/display/video.h"
#include "th01/input.h"
#include "th01/wait.h"

#include "pc98/zun/logo1.h"

static ZUN_LOGO1 m_Logo;

static void M_ShowPages(void)
{
    Video_SelectDrawingPage(m_Logo.drawing_page);
    Video_SelectVisiblePage(m_Logo.visible_page);
}

static RESULT M_Begin(const SCENE from)
{
    ZunLogo1_Init(&m_Logo, g_Video->pages);
    M_ShowPages();
    return OK;
}

static void M_Update(void)
{
    if (!Wait_TickEdge()) {
        return;
    }
    if (Input_IntroPressed()) {
        Scene_Notify(SCENE_EVENT_LOGO_END);
        return;
    }
    const bool running =
        ZunLogo1_Tick(&m_Logo, g_Video->pages, g_Assets->logo.pixels);
    M_ShowPages();
    if (!running) {
        Scene_Notify(SCENE_EVENT_LOGO_END);
        return;
    }
    GFX_COLOR palette[16];
    ZunLogo1_Palette(&m_Logo, g_Assets->logo.palette, palette);
    Video_SetPalette(palette);
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
};
