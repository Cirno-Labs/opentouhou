#include "th03/scenes/logo.h"

#include "th03/assets/state.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "pc98/zun/logo1.h"

#include <string.h>

typedef struct {
    LOGO1 logo;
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
        Logo1_Tick(&m_Logo.logo, Video_WritablePages(), sprites);
    M_ShowPages();
    return running;
}

static void M_Draw(void)
{
    const BFNT *const sprites = &g_Assets->logo;
    M_Tick(sprites->pixels);
    GFX_COLOR palette[16];
    Logo1_FadePalette(&m_Logo.logo, sprites->palette, palette);
    Video_SetPalette(palette);
    m_Logo.wait = 2;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Logo, 0, sizeof(m_Logo));
    Wait_BeginEdge(&m_Logo.edge);
    Logo1_Init(&m_Logo.logo, Video_WritablePages());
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
    const INPUT_SAMPLE *const samples = g_InputSamples;
    const bool end = !running || Input_HasLogoKey(&samples[0])
        || Input_HasLogoKey(&samples[1]);
    if (!end) {
        M_Draw();
    } else {
        Session_MarkLogoShown();
        Scene_Notify(SCENE_EVENT_LOGO_END);
    }
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
};
