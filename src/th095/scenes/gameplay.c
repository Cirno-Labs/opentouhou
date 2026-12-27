#include "th095/scenes/gameplay.h"

#include "th095/game_time.h"

#include <string.h>

#define M_CALC_PRIORITY 6

static GAMEPLAY m_Gameplay;

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    FrameTimer_Reset(&m_Gameplay.timer);
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    FrameTimer_Tick(&m_Gameplay.timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .calc_priority = M_CALC_PRIORITY,
};
