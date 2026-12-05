#include "th02/scenes/gameplay.h"

#include "th02/assets/state.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/game_manager.h"
#include "th02/input.h"
#include "th02/performance.h"
#include "th02/program.h"
#include "th02/scenes/pause.h"
#include "th02/scenes/scores.h"
#include "th02/score.h"
#include "th02/settings.h"
#include "th02/wait.h"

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
    Wait_BeginProgram();
    g_Program.display.gaiji = assets->gameplay.gaiji;
    Draw_ClipReset();
    Pause_Init();
    GameManager_Begin(
        &assets->gameplay,
        demo ? &assets->demos[session->demo_num - 1] : nullptr,
        g_Scores->sections[session->rank].records[0].score,
        g_Settings.fix_bomb_transition_overread);
    GameManager_BeginStage(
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
            Scores_MarkClear(
                session->shot_type, false, session->continues_used);
        }
    } else {
        Score_Commit();
    }
    Session_Store(
        Scores_GetMainScore(g_Score->value, session->continues_used),
        g_Score->lives, g_Score->bombs);
    Session_RaiseHighest(g_Score->value);
    if (session->rank != SESSION_EXTRA_RANK) {
        Session_SetSkill(
            Performance_GetSkill(session->rank, session->continues_used));
    }
    Scene_Request(SCENE_ENDING);
}

// Runs the stage until it pauses or waits for a frame; the pause scene
// pushed over it runs first in the next ticks.
static GAME_MANAGER_RESULT M_RunStage(void)
{
    if (GameManager_IsPaused()) {
        return GAME_MANAGER_RUNNING;
    }
    while (true) {
        const GAME_MANAGER_EVENTS events = GameManager_Update(g_Input);
        if (!events.paused) {
            return events.result;
        }
        Scene_Push(SCENE_PAUSE);
        if (GameManager_IsPaused()) {
            return events.result;
        }
    }
}

static void M_UpdatePlay(void)
{
    const SESSION *const session = g_Session;
    const GAME_MANAGER_RESULT result = M_RunStage();
    if (result == GAME_MANAGER_ENDING) {
        M_Ending(false);
    } else if (result == GAME_MANAGER_DEMO_END) {
        // A demo returns to the title through the score browse.
        Scene_Request(SCENE_SCORE_BROWSE);
    } else if (
        result == GAME_MANAGER_CLEAR
        && (session->stage < STAGE_5 || session->stage == STAGE_EXTRA)) {
        m_Held = true;
        Scene_Push(SCENE_BONUS);
    } else if (result != GAME_MANAGER_RUNNING) {
        m_Held = true;
        Scene_Push(SCENE_GAME_OVER);
    }
}

// Only the Extra bonus pops into the ending.
static void M_UpdateHeld(void)
{
    const GAME_MANAGER_RESULT result = GameManager_GetResult();
    if (result == GAME_MANAGER_ENDING) {
        M_Ending(true);
    } else if (result == GAME_MANAGER_RUNNING) {
        m_Held = false;
    }
}

static RESULT M_Begin(const SCENE from)
{
    if (from == SCENE_SCORE_ENTRY) {
        m_Held = true;
        Scene_Push(SCENE_GAME_OVER);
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
