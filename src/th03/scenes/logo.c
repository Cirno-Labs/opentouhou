#include "th03/scenes/logo.h"

#include "th03/assets/state.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/program.h"
#include "th03/wait.h"

#include "pc98/zun/logo1.h"

#include <string.h>

typedef struct {
    ZUN_LOGO1 logo;
    // The reference VSyncs counted by the last update.
    uint64_t edges;
    // VSyncs left before the next step.
    uint8_t wait;
} M_LOGO;

static M_LOGO m_Logo;

static void M_Draw(void)
{
    const BFNT *const sprites = &g_Assets->logo;
    Video_TickLogo(&m_Logo.logo, sprites->pixels);
    GFX_COLOR palette[16];
    ZunLogo1_Palette(&m_Logo.logo, sprites->palette, palette);
    Video_SetPalette(palette);
    m_Logo.wait = 2;
}

static RESULT M_Begin(const SCENE from)
{
    if (Program_SkipsLogo()) {
        Scene_Notify(SCENE_EVENT_LOGO_END);
        return OK;
    }
    memset(&m_Logo, 0, sizeof(m_Logo));
    m_Logo.edges = g_WaitVSync->edges;
    Video_BeginLogo(&m_Logo.logo);
    M_Draw();
    return OK;
}

static void M_Update(void)
{
    const bool edge = g_WaitVSync->edges != m_Logo.edges;
    m_Logo.edges = g_WaitVSync->edges;
    if (!edge || --m_Logo.wait != 0) {
        return;
    }
    const bool running = Video_TickLogo(&m_Logo.logo, g_Assets->logo.pixels);
    if (running && !Input_HasLogoKey(g_InputSamples)) {
        M_Draw();
    } else {
        Scene_Notify(SCENE_EVENT_LOGO_END);
    }
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
};
