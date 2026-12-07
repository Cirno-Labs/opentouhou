#include "th04/scenes/gameplay.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/gameplay.h"
#include "th04/scene_run.h"
#include "th04/scenes/dialogue.h"
#include "th04/session.h"

static void M_Update(void)
{
    if (IS_OK(g_SceneRun.result)) {
        SceneRun_Check(Gameplay_Update(g_SceneRun.sample));
    }
}

static RESULT M_Begin(const SCENE from)
{
    SceneRun_ClearInput();
    SESSION *const session = &g_SceneRun.session;
    if (session->demo_prepared) {
        Session_BeginDemo(session);
    } else if (session->stage == STAGE_EXTRA) {
        Session_BeginExtra(session, session->character, session->shot);
    } else {
        Session_BeginNormal(session, session->character, session->shot);
    }
    g_SceneRun.gameplay_started = true;
    if (!SceneRun_Check(Gameplay_Begin(
            &g_Assets->gameplay, session, &g_SceneRun.clock,
            &g_SceneRun.input))) {
        return OK;
    }
    Dialogue_Begin(&g_Assets->dialogue, &g_SceneRun.clock, &g_SceneRun.input);
    g_SceneRun.dialogue_started = true;
    M_Update();
    return OK;
}

static void M_End(const SCENE next)
{
    Gameplay_GetStatistics(&g_SceneRun.statistics);
}

static void M_FadeUpdate(void)
{
    if (Palette_UpdateFade(&g_SceneRun.main_fade, &g_SceneRun.clock)) {
        Scene_Notify(SCENE_EVENT_OPEN_MAINE);
    }
}

static RESULT M_FadeBegin(const SCENE from)
{
    Audio_FadeSong(4);
    Palette_BeginFade(
        &g_SceneRun.main_fade, &g_SceneRun.clock, PALETTE_BLACK_OUT, 16);
    M_FadeUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};

const SCENE_STRATEGY g_SceneMainEndFade = {
    .begin = M_FadeBegin,
    .update = M_FadeUpdate,
};
