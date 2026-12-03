#include "th06/scene.h"

#include "th06/game.h"
#include "th06/game_manager.h"
#include "th06/replay.h"
#include "th06/screens/ending.h"
#include "th06/screens/music_room.h"
#include "th06/screens/scores.h"
#include "th06/screens/title.h"

static SCENE m_Current;
static SCENE m_Requested;
static CHAIN_ELEM m_Elem;

static CHAIN_STATUS M_GoToTitle(const TITLE_MODE mode)
{
    m_Requested = SCENE_TITLE;
    return IS_OK(Title_SetUp(mode)) ? CHAIN_CONTINUE : CHAIN_QUIT;
}

// Mirrors App::OnUpdate's switch on the current scene and the one
// requested, with its gotos as direct calls to M_GoToTitle.
static CHAIN_STATUS M_Switch(void)
{
    switch (m_Current) {
    case SCENE_BOOT:
        return M_GoToTitle(TITLE_MENU);

    case SCENE_TITLE:
        switch (m_Requested) {
        case SCENE_QUIT:
            return CHAIN_QUIT;
        case SCENE_GAMEPLAY:
            return IS_OK(GameManager_Register()) ? CHAIN_CONTINUE : CHAIN_QUIT;
        case SCENE_RESET:
            return CHAIN_RESET;
        case SCENE_SCORES:
            return IS_OK(Scores_Register(SCORES_BROWSE)) ? CHAIN_CONTINUE
                                                         : CHAIN_QUIT;
        case SCENE_MUSIC_ROOM:
            return IS_OK(MusicRoom_Register()) ? CHAIN_CONTINUE : CHAIN_QUIT;
        case SCENE_ENDING:
            GameManager_Remove();
            return IS_OK(Ending_Register()) ? CHAIN_CONTINUE : CHAIN_QUIT;
        default:
            return CHAIN_CONTINUE;
        }

    case SCENE_SCORES:
        switch (m_Requested) {
        case SCENE_QUIT:
            return CHAIN_QUIT;
        case SCENE_TITLE:
            return M_GoToTitle(TITLE_MENU);
        default:
            return CHAIN_CONTINUE;
        }

    case SCENE_GAMEPLAY:
        switch (m_Requested) {
        case SCENE_QUIT:
            return CHAIN_QUIT;
        case SCENE_TITLE:
            GameManager_Remove();
            Replay_Discard();
            return M_GoToTitle(TITLE_MENU);
        case SCENE_GAME_RESULT:
            GameManager_Remove();
            return IS_OK(Scores_Register(SCORES_ENTRY)) ? CHAIN_CONTINUE
                                                        : CHAIN_QUIT;
        case SCENE_NEXT_STAGE:
            GameManager_Remove();
            if (!IS_OK(GameManager_Register())) {
                return CHAIN_QUIT;
            }
            if (m_Requested == SCENE_TITLE) {
                GameManager_Remove();
                Replay_Discard();
                return M_GoToTitle(TITLE_MENU);
            }
            m_Requested = SCENE_GAMEPLAY;
            return CHAIN_CONTINUE;
        case SCENE_REPLAY_END:
            GameManager_Remove();
            Replay_Discard();
            m_Requested = SCENE_TITLE;
            return IS_OK(Title_SetUp(TITLE_REPLAY_MENU)) ? CHAIN_CONTINUE
                                                         : CHAIN_QUIT;
        case SCENE_ENDING:
            GameManager_Remove();
            return IS_OK(Ending_Register()) ? CHAIN_CONTINUE : CHAIN_QUIT;
        default:
            return CHAIN_CONTINUE;
        }

    case SCENE_GAME_RESULT:
        switch (m_Requested) {
        case SCENE_QUIT:
            Replay_Discard();
            return CHAIN_QUIT;
        case SCENE_TITLE:
            Replay_Discard();
            return M_GoToTitle(TITLE_MENU);
        default:
            return CHAIN_CONTINUE;
        }

    case SCENE_MUSIC_ROOM:
        switch (m_Requested) {
        case SCENE_QUIT:
            return CHAIN_QUIT;
        case SCENE_TITLE:
            return M_GoToTitle(TITLE_MENU);
        default:
            return CHAIN_CONTINUE;
        }

    case SCENE_ENDING:
        switch (m_Requested) {
        case SCENE_QUIT:
            return CHAIN_QUIT;
        case SCENE_TITLE:
            return M_GoToTitle(TITLE_MENU);
        case SCENE_GAME_RESULT:
            return IS_OK(Scores_Register(SCORES_ENTRY)) ? CHAIN_CONTINUE
                                                        : CHAIN_QUIT;
        default:
            return CHAIN_CONTINUE;
        }

    default:
        return CHAIN_CONTINUE;
    }
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    Buttons_Update(&g_Input);
    if (m_Current != m_Requested) {
        const CHAIN_STATUS status = M_Switch();
        if (status == CHAIN_QUIT || status == CHAIN_RESET) {
            return status;
        }
        Buttons_Clear();
        m_Current = m_Requested;
    }
    return CHAIN_CONTINUE;
}

RESULT Scene_Register(void)
{
    m_Current = SCENE_BOOT;
    m_Requested = SCENE_NONE;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, 0);
}

void Scene_Request(const SCENE scene)
{
    m_Requested = scene;
}

SCENE Scene_Get(void)
{
    return m_Current;
}

SCENE Scene_GetRequested(void)
{
    return m_Requested;
}
