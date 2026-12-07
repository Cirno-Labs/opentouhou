#include "th02/scenes/gameplay.h"

#include "th02/assets/state.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/gameplay.h"
#include "th02/high_scores.h"
#include "th02/input.h"
#include "th02/performance.h"
#include "th02/scenes/high_scores.h"
#include "th02/scenes/pause.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "pc98/zun/palette.h"

#include <string.h>

// Gameplay holds while bonus or game over runs over it, and resumes the
// tick after it pops.
static bool m_Held;

// Starts the session's first stage, or its demo.
static void M_Start(void)
{
    const PROGRAM_ASSETS *const assets = g_Assets;
    const SESSION *const session = g_Session;
    const bool demo = session->demo_num != 0;
    Text_SetGaiji(assets->gameplay.gaiji);
    Draw_ClipReset();
    Pause_Init();
    Gameplay_Begin(
        &assets->gameplay,
        demo ? &assets->demos[session->demo_num - 1] : nullptr,
        g_HighScores->lists[session->difficulty].entries[0].score,
        g_Settings->fix_bomb_transition_overread);
    Gameplay_BeginStage(
        &assets->stages[session->stage],
        &assets->stage_patterns[session->stage],
        &assets->bombs[session->shot_type]);
    m_Held = false;
}

// Closes the run for MAINE and hands over to the ending.
static void M_Ending(const bool extra)
{
    const SESSION *const session = g_Session;
    if (!extra) {
        Palette_SetTone(0);
        if (session->continues_used == 0) {
            HighScores_MarkClear(
                session->shot_type, false, session->continues_used);
        }
    } else {
        Score_Commit();
    }
    Session_Store(
        HighScores_GetMainScore(g_Score->value, session->continues_used),
        g_Score->lives, g_Score->bombs);
    Session_RaiseHighest(g_Score->value);
    if (session->difficulty != SESSION_EXTRA_DIFFICULTY) {
        Session_SetSkill(
            Performance_GetSkill(session->difficulty, session->continues_used));
    }
    Scene_Notify(SCENE_EVENT_GAME_CLEAR);
}

// Runs the stage until it pauses or waits for a frame; the pause scene
// pushed over it runs first in the next ticks.
static GAMEPLAY_RESULT M_RunStage(void)
{
    if (Scene_IsOpen(SCENE_PAUSE)) {
        return GAMEPLAY_RUNNING;
    }
    while (true) {
        const GAMEPLAY_EVENTS events = Gameplay_Update(g_InputSample);
        if (!events.paused) {
            return events.result;
        }
        Scene_Notify(SCENE_EVENT_PAUSE);
        if (Scene_IsOpen(SCENE_PAUSE)) {
            return events.result;
        }
    }
}

static void M_UpdatePlay(void)
{
    const SESSION *const session = g_Session;
    const GAMEPLAY_RESULT result = M_RunStage();
    if (result == GAMEPLAY_ENDING) {
        M_Ending(false);
    } else if (result == GAMEPLAY_DEMO_END) {
        Scene_Notify(SCENE_EVENT_DONE);
    } else if (
        result == GAMEPLAY_CLEAR
        && (session->stage < STAGE_5 || session->stage == STAGE_EXTRA)) {
        m_Held = true;
        Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
    } else if (result != GAMEPLAY_RUNNING) {
        m_Held = true;
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    }
}

// Only the Extra bonus pops into the ending.
static void M_UpdateHeld(void)
{
    const GAMEPLAY_RESULT result = Gameplay_GetResult();
    if (result == GAMEPLAY_ENDING) {
        M_Ending(true);
    } else if (result == GAMEPLAY_RUNNING) {
        m_Held = false;
    }
}

static RESULT M_Begin(const SCENE from)
{
    if (from == SCENE_SCORE_ENTRY) {
        m_Held = true;
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    } else {
        M_Start();
    }
    return OK;
}

static void M_Update(void)
{
    if (m_Held) {
        M_UpdateHeld();
    } else {
        M_UpdatePlay();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
};
