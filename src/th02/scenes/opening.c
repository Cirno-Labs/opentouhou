#include "th02/scenes/opening.h"

#include "th02/assets/state.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/scenes/title.h"
#include "th02/session.h"

#include "pc98/zun/palette.h"

static RESULT M_Begin(const SCENE from)
{
    Palette_SetTone(0);
    Text_ClearConsole();
    Draw_ClipReset();
    Text_SetGaiji(g_Assets->title.gaiji);
    Title_Restart();
    const bool demo = from == SCENE_GAMEPLAY && g_Session->demo_num != 0;
    Scene_Notify(demo ? SCENE_EVENT_OPEN_SCORES : SCENE_EVENT_DONE);
    return OK;
}

static void M_Update(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
};
