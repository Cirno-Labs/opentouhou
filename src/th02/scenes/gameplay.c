#include "th02/scenes/gameplay.h"

#include "th02/audio.h"
#include "th02/bomb.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/effects.h"
#include "th02/gameplay.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/items.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/program.h"
#include "th02/score.h"
#include "th02/screens/bonus.h"
#include "th02/screens/game_over.h"
#include "th02/screens/pause.h"
#include "th02/screens/scores.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include <string.h>

typedef enum {
    M_PLAY,
    M_BONUS,
    M_STAGE_LEAVE,
    M_GAME_OVER,
} M_PHASE;

typedef struct {
    M_PHASE phase;
    HUD_WIPE stage_leave;
} M_GAMEPLAY;

static M_GAMEPLAY m_Scene;
static const uint8_t m_NoSlack[BOMB_TAIL_SLACK];

static void M_SetPhase(const M_PHASE phase)
{
    m_Scene.phase = phase;
    g_Program.run.game_over = phase == M_GAME_OVER;
}

// Starts the session's first stage, or its demo.
static void M_Start(void)
{
    PROGRAM_ASSETS *const assets = &g_Program.assets;
    SESSION *const session = &g_Program.run.session;
    const bool demo = session->demo_num != 0;
    Wait_BeginProgram();
    const FONTS_TRAM_LOADER font = Fonts_GetTramLoader(&g_Program.display.font);
    Sprites_BuildBombTail(
        &font, demo, demo ? m_NoSlack : assets->bomb_slack, assets->bomb_tail);
    if (demo) {
        Sprites_FillDemoBombSlack(
            &assets->gameplay.patterns, assets->bomb_slack);
    }
    g_Program.display.gaiji = assets->gameplay.gaiji;
    Draw_ClipReset();
    Pause_Init();
    Gameplay_Begin(
        session, &assets->gameplay,
        demo ? &assets->demos[session->demo_num - 1] : nullptr,
        g_Program.run.scores.sections[session->rank].records[0].score,
        g_Settings.fix_bomb_transition_overread, assets->bomb_tail);
    Gameplay_BeginStage(
        &assets->stages[session->stage],
        &assets->stage_patterns[session->stage],
        &assets->bombs[session->shot_type]);
    memset(&m_Scene, 0, sizeof(m_Scene));
    M_SetPhase(M_PLAY);
}

// Closes the run for MAINE and hands over to the ending.
static void M_Ending(const bool extra)
{
    SESSION *const session = &g_Program.run.session;
    if (!extra) {
        Palette_SetTone(0);
        if (session->continues_used == 0) {
            g_Program.run.save_scores =
                Saves_RecordClear(
                    &g_Program.run.scores, session->shot_type, false,
                    session->continues_used)
                >= 0;
        }
    } else {
        Score_Commit();
    }
    session->score =
        Scores_GetMainScore(g_Score->value, session->continues_used);
    session->highest_score = session->highest_score > g_Score->value
        ? session->highest_score
        : g_Score->value;
    session->lives = g_Score->lives;
    session->bombs = g_Score->bombs;
    if (session->rank != SESSION_EXTRA_RANK) {
        session->skill =
            Performance_GetSkill(session->rank, session->continues_used);
    }
    Scene_Request(SCENE_ENDING);
}

static void M_BeginBonus(void)
{
    const SESSION *const session = &g_Program.run.session;
    const BONUS_RUN run = {
        .rank = session->rank,
        .performance = g_Performance->value,
        .point_items = g_Items->point_count,
        .bombs_used = g_Bomb->stage_bombs,
        .misses = g_PlayerMiss->stage_misses,
        .start_bombs = session->start_bombs,
        .start_lives = session->start_lives,
        .sigma_frames = g_Stage->world.extra_boss_frames,
    };
    const BONUS_RESULT result = Bonus_Begin(
        &g_Program.assets.gameplay.bonus, &run, session->stage == STAGE_EXTRA,
        session->stage < STAGE_3 || session->stage == STAGE_EXTRA ? 2 : 1,
        g_Input);
    Stage_SetKeys(result.keys);
    M_SetPhase(M_BONUS);
}

static void M_UpdateBonus(void)
{
    if (!Bonus_Update(g_Input).complete) {
        return;
    }
    SESSION *const session = &g_Program.run.session;
    if (session->stage == STAGE_EXTRA) {
        g_Program.run.save_scores =
            Saves_RecordClear(
                &g_Program.run.scores, session->shot_type, true,
                session->continues_used)
            >= 0;
        Score_ClearDelta();
        session->stage = STAGE_ENDING;
        M_Ending(true);
        return;
    }
    Hud_BeginWipe(&m_Scene.stage_leave, true);
    M_SetPhase(M_STAGE_LEAVE);
}

static void M_UpdateStageLeave(void)
{
    if (!Hud_UpdateWipe(&m_Scene.stage_leave)) {
        return;
    }
    PROGRAM_ASSETS *const assets = &g_Program.assets;
    SESSION *const session = &g_Program.run.session;
    Score_ClearDelta();
    const uint8_t completed_stage = session->stage;
    session->stage++;
    if (completed_stage < STAGE_3) {
        Effects_SetSparkDrift(0);
    }
    if (completed_stage == STAGE_1) {
        Effects_StopLightning();
    }
    Audio_FadeSong(40);
    Draw_ClipReset();
    Gameplay_BeginStage(
        &assets->stages[session->stage],
        &assets->stage_patterns[session->stage],
        &assets->bombs[session->shot_type]);
    M_SetPhase(M_PLAY);
}

static void M_UpdateGameOver(void)
{
    const GAME_OVER_RESULT result =
        GameOver_Update(Input_Sense(g_Input)).result;
    if (result == GAME_OVER_NAME) {
        Scene_Request(SCENE_SCORE_ENTRY);
    } else if (result == GAME_OVER_RESUME || result == GAME_OVER_EXIT) {
        Gameplay_EndCredit(result == GAME_OVER_RESUME);
        if (result == GAME_OVER_RESUME) {
            M_SetPhase(M_PLAY);
        } else {
            Scene_Request(SCENE_TITLE);
        }
    }
}

// Runs the stage until it pauses or waits for a frame; the pause scene
// pushed over it runs first in the next ticks.
static GAMEPLAY_RESULT M_RunStage(void)
{
    if (Gameplay_IsPaused()) {
        return GAMEPLAY_RUNNING;
    }
    while (true) {
        const GAMEPLAY_EVENTS events = Gameplay_Update(g_Input);
        if (!events.paused) {
            return events.result;
        }
        Scene_Push(SCENE_PAUSE);
        if (Gameplay_IsPaused()) {
            return events.result;
        }
    }
}

static void M_UpdatePlay(void)
{
    const SESSION *const session = &g_Program.run.session;
    const GAMEPLAY_RESULT result = M_RunStage();
    if (result == GAMEPLAY_ENDING) {
        M_Ending(false);
    } else if (result == GAMEPLAY_DEMO_END) {
        Scene_Request(SCENE_TITLE);
    } else if (
        result == GAMEPLAY_CLEAR
        && (session->stage < STAGE_5 || session->stage == STAGE_EXTRA)) {
        M_BeginBonus();
    } else if (result != GAMEPLAY_RUNNING) {
        SESSION *const run = &g_Program.run.session;
        Score_Commit();
        run->score = Scores_GetMainScore(g_Score->value, run->continues_used);
        run->lives = g_Score->lives;
        run->bombs = g_Score->bombs;
        run->start_power = (int8_t)g_Player->power;
        GameOver_Begin(run);
        M_SetPhase(M_GAME_OVER);
    }
}

static RESULT M_Begin(const SCENE from)
{
    if (from == SCENE_SCORE_ENTRY) {
        GameOver_Resume();
        M_SetPhase(M_GAME_OVER);
        M_UpdateGameOver();
    } else {
        M_Start();
    }
    return OK;
}

static void M_Update(void)
{
    switch (m_Scene.phase) {
    case M_PLAY:
        M_UpdatePlay();
        break;
    case M_BONUS:
        M_UpdateBonus();
        break;
    case M_STAGE_LEAVE:
        M_UpdateStageLeave();
        break;
    case M_GAME_OVER:
        M_UpdateGameOver();
        break;
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
};
