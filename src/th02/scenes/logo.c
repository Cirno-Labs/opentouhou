#include "th02/scenes/logo.h"

#include "th02/assets/loaders/sprites.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/logo1.h"
#include "shell/game/files.h"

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
    const BFNT *const sprites = &g_Program.assets.logo;
    Video_TickLogo(&m_Logo.logo, sprites->pixels);
    GFX_COLOR palette[16];
    ZunLogo1_Palette(&m_Logo.logo, sprites->palette, palette);
    Video_SetPalette(palette);
    m_Logo.wait = 2;
}

int32_t Logo_GetFrame(void)
{
    return m_Logo.logo.frame;
}

static RESULT M_Init(void)
{
    return Sprites_LoadLogo(
        Shell_GetFiles(), Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.logo);
}

static RESULT M_Begin(SCENE)
{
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
    const bool running =
        Video_TickLogo(&m_Logo.logo, g_Program.assets.logo.pixels);
    if (running && !Input_HasLogoKey(g_Input)) {
        M_Draw();
    } else {
        Scene_Request(SCENE_TITLE);
    }
}

const SCENE_STRATEGY g_SceneLogo = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
