#include "th04/scenes/main_end_fade.h"

#include "th04/audio.h"
#include "th04/display/fade.h"

#include "pc98/zun/palette.h"

static FADE m_Fade;

static void M_Update(void)
{
    if (Fade_Update(&m_Fade)) {
        Scene_Notify(SCENE_EVENT_OPEN_ENDING);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Audio_FadeSong(4);
    Fade_Begin(&m_Fade, PALETTE_FADE_TO_BLACK, 16);
    M_Update();
    return OK;
}

const SCENE_STRATEGY g_SceneMainEndFade = {
    .begin = M_Begin,
    .update = M_Update,
};
