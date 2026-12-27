#include "th095/scenes/gameplay.h"

#include "th095/game_time.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 6
// The calcs that the scene's load takes, one for the textures of each ANM
// file that it loads; the stage runs once it ends.
#define M_LOAD_CALCS 5

static GAMEPLAY m_Gameplay;

static CHAIN_ELEM m_LoadElem;
static int32_t m_LoadCalcs;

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

static void M_End(const SCENE next)
{
    Chain_Remove(&m_LoadElem);
    Stage_Remove();
    Render_SetClearColor(COLOR_ARGB(0xff, 0x00, 0x00, 0x00));
}

static CHAIN_STATUS M_RunLoad(void *const arg)
{
    if (++m_LoadCalcs <= M_LOAD_CALCS) {
        return CHAIN_CONTINUE;
    }
    Result_Log(Stage_Register(), LOG_LEVEL_ERROR);
    return CHAIN_REMOVE;
}

RESULT Gameplay_Load(void)
{
    MUST(Stage_Load(g_Session->world));
    m_LoadCalcs = 0;
    Chain_InitElem(&m_LoadElem, M_RunLoad, nullptr);
    return Chain_AddCalc(&m_LoadElem, M_CALC_PRIORITY);
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
