#include "th08/scenes/bonus.h"

#include "th08/buttons.h"
#include "th08/gui.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/scene.h"
#include "th08/session.h"

#include <string.h>

#define M_CALC_PRIORITY 1
#define M_CLOCK_END 12

typedef struct {
    bool decided;
    bool waits_for_ok; // the event waits for the OK button
    SCENE_EVENT event; // where the stage leads
} M_BONUS;

static M_BONUS m_Bonus;

// Moves the replay on to the next stage it holds, or ends it.
static SCENE_EVENT M_NextReplayStage(void)
{
    for (int32_t stage = g_Session->run.stage + 1; stage < STAGE_COUNT;
         stage++) {
        if (Replay_HasStage(stage)) {
            Session_SetStage(stage);
            return SCENE_EVENT_NEXT_STAGE;
        }
    }
    return SCENE_EVENT_REPLAY_END;
}

// Marks the stage cleared and picks where it leads. Returns whether the
// scene leaves at once; otherwise it leaves from the next calc, after the
// OK button unless the stage was a final one.
static bool M_Decide(void)
{
    Progress_MarkStageCleared();
    Session_ShowScore();
    const bool final = g_Session->run.stage >= STAGE_6A;
    m_Bonus.waits_for_ok = !final && !g_Session->run.in_replay;
    if (g_Session->run.in_practice) {
        m_Bonus.event = SCENE_EVENT_ENTER_SCORE;
        return false;
    }
    if (!final) {
        if (g_Session->run.in_replay) {
            Gui_StartLoadingBar();
            m_Bonus.event = M_NextReplayStage();
            return true;
        }
        if (g_Session->night.clock >= M_CLOCK_END) {
            m_Bonus.event = SCENE_EVENT_GAME_CLEAR;
            return false;
        }
        Session_AdvanceStage();
        Gui_StartLoadingBar();
        m_Bonus.event = SCENE_EVENT_NEXT_STAGE;
        return true;
    }
    if (g_Session->run.in_replay) {
        m_Bonus.event = SCENE_EVENT_REPLAY_END;
        return true;
    }
    Session_MarkCleared();
    if (g_Session->run.difficulty >= DIFFICULTY_EXTRA) {
        Progress_MarkExtraCleared();
        m_Bonus.event = SCENE_EVENT_ENTER_SCORE;
        return false;
    }
    m_Bonus.event = SCENE_EVENT_GAME_CLEAR;
    return false;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Bonus, 0, sizeof(m_Bonus));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (!m_Bonus.decided) {
        m_Bonus.decided = true;
        if (M_Decide()) {
            Scene_Notify(m_Bonus.event);
        }
        return CHAIN_STOP;
    }
    if (!m_Bonus.waits_for_ok || Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Scene_Notify(m_Bonus.event);
    }
    return CHAIN_STOP;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
