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

// Names the steps of the scene. The draws of the stage stop once the
// first calc has decided.
typedef enum {
    // the first calc marks the stage cleared and picks where it leads
    M_DECIDING,
    // the event goes out in the next calc
    M_LEAVING_NEXT_CALC,
    // the event goes out on a press of shoot or confirm
    M_WAITING_FOR_OK,
    // the next calc stands for the original's load of the next stage: the
    // event goes out with shoot or confirm down in it
    M_HOLDING_LOAD,
    // the load missed the press, and the event goes out on one
    M_WAITING_AFTER_LOAD,
    // the event went out
    M_LEFT,
} M_STATE;

typedef struct {
    M_STATE state;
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

// Marks the stage cleared, picks where it leads and returns the next
// step, M_LEFT to leave in this calc: a stage before 6A starts at once
// on a press in this calc, and else holds the draws for the load. A
// practice and the end of the night wait for a press; a final stage
// leaves in the next calc.
static M_STATE M_Decide(void)
{
    Progress_MarkStageCleared();
    Session_ShowScore();
    const bool final = g_Session->run.stage >= STAGE_6A;
    if (g_Session->run.in_practice) {
        m_Bonus.event = SCENE_EVENT_ENTER_SCORE;
        if (final || g_Session->run.in_replay) {
            return M_LEAVING_NEXT_CALC;
        }
        return M_WAITING_FOR_OK;
    }
    if (!final) {
        if (g_Session->run.in_replay) {
            Gui_StartLoadingBar();
            m_Bonus.event = M_NextReplayStage();
            return M_LEFT;
        }
        if (g_Session->night.clock >= M_CLOCK_END) {
            m_Bonus.event = SCENE_EVENT_GAME_CLEAR;
            return M_WAITING_FOR_OK;
        }
        Session_AdvanceStage();
        Gui_StartLoadingBar();
        m_Bonus.event = SCENE_EVENT_NEXT_STAGE;
        if (!Session_LoadWaitsForPress(g_Session->run.stage)
            || Buttons_IsPressed(BUTTONS_MASK_ok)) {
            return M_LEFT;
        }
        return M_HOLDING_LOAD;
    }
    if (g_Session->run.in_replay) {
        m_Bonus.event = SCENE_EVENT_REPLAY_END;
        return M_LEFT;
    }
    Session_MarkCleared();
    if (g_Session->run.difficulty >= DIFFICULTY_EXTRA) {
        Progress_MarkExtraCleared();
        m_Bonus.event = SCENE_EVENT_ENTER_SCORE;
        return M_LEAVING_NEXT_CALC;
    }
    m_Bonus.event = SCENE_EVENT_GAME_CLEAR;
    return M_LEAVING_NEXT_CALC;
}

// Sends the event out. The original's game manager stops drawing the
// stage from the calc that picks the next scene, so the screen keeps the
// last frame, which the next stage's loading bar copies.
static void M_Leave(void)
{
    m_Bonus.state = M_LEFT;
    Scene_Notify(m_Bonus.event);
}

static CHAIN_STATUS M_HoldDraw(void *const arg)
{
    return m_Bonus.state != M_DECIDING ? CHAIN_STOP : CHAIN_CONTINUE;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Bonus, 0, sizeof(m_Bonus));
    Chain_InitElem(&m_HoldElem, M_HoldDraw, nullptr);
    return Chain_AddDraw(&m_HoldElem, M_HOLD_PRIORITY);
}

// Ends the hold of the next stage's load if shoot or confirm is down,
// reading the buttons anew: the original's load clears them, so a held
// one counts. It runs before the scene flow applies a switch, so that
// the next stage starts in this calc.
static void M_BeginCalc(void)
{
    if (m_Bonus.state != M_HOLDING_LOAD) {
        return;
    }
    m_Bonus.state = M_WAITING_AFTER_LOAD;
    Buttons_Load(1);
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_Leave();
    }
}

static CHAIN_STATUS M_Update(void)
{
    switch (m_Bonus.state) {
    case M_DECIDING: {
        const M_STATE state = M_Decide();
        if (state == M_LEFT) {
            M_Leave();
        } else {
            m_Bonus.state = state;
        }
        break;
    }
    case M_LEAVING_NEXT_CALC:
        M_Leave();
        break;
    case M_WAITING_FOR_OK:
    case M_HOLDING_LOAD:
    case M_WAITING_AFTER_LOAD:
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_Leave();
        }
        break;
    case M_LEFT:
        break;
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
    .begin_calc = M_BeginCalc,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
