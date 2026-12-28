#include "th03/scenes/battle.h"

#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/gameplay.h"
#include "th03/scenes/pause.h"
#include "th03/scenes/stage_intro.h"
#include "th03/session.h"

static RESULT M_Begin(const SCENE from)
{
    Pause_Init();
    MUST(Gameplay_Begin(
        &g_Assets->battle,
        &g_Assets->stage_intro.enemies[StageIntro_GetEnemy()]));
    Gameplay_Update();
    return OK;
}

static void M_End(const SCENE next)
{
    Audio_StopSong();
    Gameplay_End();
    if (next == SCENE_WINNER) {
        Session_AdvanceStage();
    }
}

static void M_Update(void)
{
    Gameplay_Update();
}

const SCENE_STRATEGY g_SceneBattle = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
