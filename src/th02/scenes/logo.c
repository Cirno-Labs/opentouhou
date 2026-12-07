#include "th02/scenes/logo.h"

#include "th02/assets/loaders/sprites.h"
#include "th02/assets/state.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/logo1.h"
#include "shell/game.h"

#include <string.h>

typedef struct {
    ZUN_LOGO1 logo;
    // The reference VSyncs counted by the last update.
    VSYNC_WAIT edge;
    // VSyncs left before the next step.
    uint8_t wait;
} M_LOGO;

static M_LOGO m_Logo;

static void M_ShowPages(void)
{
    Video_AccessPage(m_Logo.logo.drawing_page);
    Video_ShowPage(m_Logo.logo.visible_page);
}

static bool M_Tick(const uint8_t *const sprites)
{
    const bool running =
        ZunLogo1_Tick(&m_Logo.logo, Video_WritablePages(), sprites);
    M_ShowPages();
    return running;
}

static void M_Draw(void)
{
    const BFNT *const sprites = &g_Assets->logo;
    M_Tick(sprites->pixels);
    GFX_COLOR palette[16];
    ZunLogo1_Palette(&m_Logo.logo, sprites->palette, palette);
    Video_SetPalette(palette);
    m_Logo.wait = 2;
}

static RESULT M_Begin(SCENE)
{
    memset(&m_Logo, 0, sizeof(m_Logo));
    Wait_BeginEdge(&m_Logo.edge);
    ZunLogo1_Init(&m_Logo.logo, Video_WritablePages());
    M_ShowPages();
    M_Draw();
    return OK;
}

static void M_Update(void)
{
    const bool edge = Wait_EdgeReady(&m_Logo.edge);
    Wait_BeginEdge(&m_Logo.edge);
    if (!edge || --m_Logo.wait != 0) {
        return;
    }
    const bool running = M_Tick(g_Assets->logo.pixels);
    if (running && !Input_HasLogoKey(g_InputSample)) {
        M_Draw();
    } else {
        Scene_Notify(SCENE_EVENT_LOGO_END);
    }
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
};
