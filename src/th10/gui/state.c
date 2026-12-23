#include "th10/gui/state.h"

#include "th10/game_time.h"
#include "th10/gui/draw.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 0x18
#define M_LAYER 15
#define M_FULL_POWER_SCRIPT 73
#define M_EXTEND_SCRIPT 75
#define M_FIRST_STAGE_SCRIPT 79
#define M_DIFFICULTY_SCRIPT 107
#define M_PRACTICE_SCRIPT 113
#define M_SCORE_STEP_MAX 0x8d55e
// Shows the ninth digit once a row reaches it, in units of ten.
#define M_NINTH_DIGIT_SCORE 100000000
#define M_HIGH_SCORE_FRAME 20

// Hold the scores, in units of ten, that give the next extend, outside and
// in the Extra stage. The last of each is out of reach.
static const int32_t m_ExtendScores[] = {
    2000000, 4000000, 8000000, 15000000, 1000000000,
};

static const int32_t m_ExtraExtendScores[] = {
    3000000,
    10000000,
    1000000000,
};

static GUI m_Gui;
static CHAIN_ELEM m_CalcElem;

const GUI *const g_Gui = &m_Gui;

static void M_ClimbScore(void)
{
    const int32_t score = g_Session->score.value;
    if (score == m_Gui.displayed_score) {
        return;
    }
    const int32_t old_displayed = m_Gui.displayed_score;
    int32_t step = (score - m_Gui.displayed_score) / 32;
    if (step >= M_SCORE_STEP_MAX) {
        step = M_SCORE_STEP_MAX;
    } else if (step == 0) {
        step = 1;
    }
    if (m_Gui.score_velocity < step) {
        m_Gui.score_velocity = step;
    }
    if (m_Gui.score_velocity > score - m_Gui.displayed_score) {
        m_Gui.score_velocity = score - m_Gui.displayed_score;
    }
    m_Gui.displayed_score += m_Gui.score_velocity;
    if (m_Gui.displayed_score >= score) {
        m_Gui.score_velocity = 0;
    }
    if (m_Gui.displayed_score >= M_NINTH_DIGIT_SCORE
        && old_displayed < M_NINTH_DIGIT_SCORE) {
        Gui_ShowNinthDigit(false);
    }
}

// Raises the high score to the score shown once past it, and shows the
// ninth digit of either row as it reaches it.
static void M_KeepHighScore(void)
{
    if (g_Session->score.high < m_Gui.displayed_score) {
        Session_RaiseHighScore(m_Gui.displayed_score);
    }
    if (m_Gui.timer.current < M_HIGH_SCORE_FRAME) {
        return;
    }
    const int32_t high = g_Session->score.high;
    if (high >= M_NINTH_DIGIT_SCORE
        && m_Gui.previous_high_score < M_NINTH_DIGIT_SCORE) {
        Gui_ShowNinthDigit(true);
    }
    m_Gui.previous_high_score = high;
}

static void M_ShowBanner(const int32_t script)
{
    Anm_Remove(&m_Gui.banner);
    m_Gui.banner = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, script, M_LAYER);
}

// Gives an extend once the score shown reaches the next extend score,
// outside practice. Below the most lives, an extend plays its sound and
// shows its banner.
static void M_Extend(void)
{
    if (g_Session->run.practice) {
        return;
    }
    const bool extra = g_Session->run.difficulty == DIFFICULTY_EXTRA;
    const int32_t *const scores = extra ? m_ExtraExtendScores : m_ExtendScores;
    if (m_Gui.displayed_score < scores[g_Session->player.extends]) {
        return;
    }
    const bool full = g_Session->player.lives >= SESSION_LIVES_MAX;
    Session_Extend();
    if (!full) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        M_ShowBanner(M_EXTEND_SCRIPT);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    Gui_Update();
    return CHAIN_CONTINUE;
}

// Spawns the frame around the play area, the stage logo or in practice its
// caption, the first stage's
// caption before any extend or continue, and the difficulty caption on the
// layer of the interface.
static void M_SpawnCaptions(void)
{
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 0, M_LAYER);
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 1, M_LAYER);
    if (g_Session->run.practice) {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_PRACTICE_SCRIPT, M_LAYER);
    } else {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 0, M_LAYER);
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 1, M_LAYER);
    }
    const bool first = g_Session->run.stage == STAGE_1;
    if (first && g_Session->player.extends == 0
        && g_Session->player.continues == 0) {
        Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_FIRST_STAGE_SCRIPT, M_LAYER);
    }
    const int32_t difficulty = M_DIFFICULTY_SCRIPT + g_Session->run.difficulty;
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, difficulty, M_LAYER);
}

RESULT Gui_Register(void)
{
    MUST(Anm_LoadCached(GUI_SLOT, "front.anm"), "front.anm");
    const char *const logo = Session_GetRoute()->logo_anm_path;
    MUST(Anm_LoadCached(GUI_LOGO_SLOT, logo), "%s", logo);
    memset(&m_Gui, 0, sizeof(m_Gui));
    m_Gui.displayed_score = g_Session->score.value;
    FrameTimer_Reset(&m_Gui.timer);
    Gui_StartPanel();
    M_SpawnCaptions();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Gui_Update(void)
{
    M_ClimbScore();
    M_KeepHighScore();
    Gui_StepPanel(m_Gui.displayed_score);
    M_Extend();
    FrameTimer_Tick(&m_Gui.timer, GameTime_GetSpeed());
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void Gui_ShowFullPowerBanner(void)
{
    M_ShowBanner(M_FULL_POWER_SCRIPT);
}
