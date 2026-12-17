#include "th08/scenes/bonus.h"

#include "th08/buttons.h"
#include "th08/gui.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/scene.h"
#include "th08/session.h"

#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 1
// The original's game manager draws here and holds the draws after it.
#define M_HOLD_PRIORITY 5
#define M_CLOCK_END 12

typedef struct {
    bool decided;
    bool holds_draw; // the stage stopped drawing
    bool waits_for_ok; // the event waits for the OK button
    SCENE_EVENT event; // where the stage leads
} M_BONUS;

static M_BONUS m_Bonus;
static CHAIN_ELEM m_HoldElem;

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
// OK button unless the stage was a final one. A final stage starts at
// once; another on a press in this calc or on the button down in the
// next, which stands for the original's load, or else it waits for a
// press, as the original's loading thread does at its end, and starts in
// the calc after it.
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
        if (g_Session->run.stage >= STAGE_6A
            || Buttons_IsPressed(BUTTONS_MASK_ok)) {
            return true;
        }
        m_Bonus.holds_draw = true;
        Scene_NotifyOnOk(m_Bonus.event);
        return false;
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

// Sends the event out. The original's game manager stops drawing the
// stage from the calc that picks the next scene, so the screen keeps the
// last frame, which the next stage's loading bar copies.
static void M_Leave(void)
{
    m_Bonus.holds_draw = true;
    Scene_Notify(m_Bonus.event);
}

static CHAIN_STATUS M_HoldDraw(void *const arg)
{
    return m_Bonus.holds_draw ? CHAIN_STOP : CHAIN_CONTINUE;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Bonus, 0, sizeof(m_Bonus));
    Chain_InitElem(&m_HoldElem, M_HoldDraw, nullptr);
    return Chain_AddDraw(&m_HoldElem, M_HOLD_PRIORITY);
}

static CHAIN_STATUS M_Update(void)
{
    if (!m_Bonus.decided) {
        m_Bonus.decided = true;
        if (M_Decide()) {
            M_Leave();
        }
        return CHAIN_STOP;
    }
    if (!m_Bonus.waits_for_ok || Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_Leave();
    }
    return CHAIN_STOP;
}

static void M_End(const SCENE to)
{
    Chain_Remove(&m_HoldElem);
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
