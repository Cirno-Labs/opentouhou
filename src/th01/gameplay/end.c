#include "th01/extend.h"
#include "th01/gameplay/private.h"
#include "th01/orb.h"
#include "th01/palette.h"
#include "th01/pellets.h"
#include "th01/scene.h"
#include "th01/session.h"
#include "th01/sound.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"
#include "th01/video.h"
#include "th01/vsync_irq.h"

typedef enum {
    GP_END_VICTORY_DELAY,
    GP_END_SWITCH,
} GAMEPLAY_END_PHASE;

// Names the program that game_switch_binary's black-out leads to: REIIDEN
// again for a boss stage or a Continue, OP or FUUIN.
typedef enum {
    GAMEPLAY_SWITCH_STAGE,
    GAMEPLAY_SWITCH_CONTINUE,
    GAMEPLAY_SWITCH_OPENING,
    GAMEPLAY_SWITCH_ENDING,
} GAMEPLAY_SWITCH;

static GAMEPLAY_END_PHASE m_EndPhase;
static GAMEPLAY_SWITCH m_SwitchTo;

static void M_BeginSwitch(const GAMEPLAY_SWITCH to)
{
    m_SwitchTo = to;
    Palette_BeginFade(
        &g_GameManager.switch_fade, &g_Palette, PALETTE_FADE_BLACK_OUT);
    VSyncIrq_BeginWait(&g_GameManager.wait);
    g_GameManager.step = GameplayEnd_Step;
    m_EndPhase = GP_END_SWITCH;
}

static void M_Switch(void)
{
    switch (m_SwitchTo) {
    case GAMEPLAY_SWITCH_STAGE:
        GameManager_Reset();
        Sound_Load(11);
        Sound_Play();
        return;
    case GAMEPLAY_SWITCH_CONTINUE:
        Session_Continue(g_Pellets->speed, (int16_t)Extend_ResidentLives());
        GameManager_Reset();
        g_GameManager.bgm_started = true;
        return;
    case GAMEPLAY_SWITCH_OPENING:
        g_GameManager.step = nullptr;
        Scene_Request(SCENE_TITLE);
        return;
    case GAMEPLAY_SWITCH_ENDING:
        g_GameManager.step = nullptr;
        Scene_Request(SCENE_ENDING);
        return;
    }
}

void GameManager_EndBonus(void)
{
    if (g_Pellets->speed < 0) {
        Pellets_SetSpeed(0);
    }
    GameManager_SyncSession();
    if (g_Session.stage_id % 5 == 4 || g_Stage.boss != BOSS_NONE) {
        Sound_Fade();
        M_BeginSwitch(GAMEPLAY_SWITCH_STAGE);
    } else {
        Orb_LeavePortal();
        Video_SelectDrawingPage(1);
        StageObjects_PutAllBackgrounds();
        Video_SelectDrawingPage(0);
        GameplayStage_Begin();
    }
}

void GameManager_Continue(void)
{
    M_BeginSwitch(GAMEPLAY_SWITCH_CONTINUE);
}

void GameManager_Quit(void)
{
    M_BeginSwitch(GAMEPLAY_SWITCH_OPENING);
}

void GameplayEnd_BeginVictory(void)
{
    GameManager_SyncSession();
    g_Session.ending = g_Session.route == SESSION_ROUTE_MAKAI
        ? SESSION_END_MAKAI
        : SESSION_END_JIGOKU;
    if (g_Stage.score > g_Session.highest_score) {
        g_Session.highest_score = g_Stage.score;
    }
    g_GameManager.step = GameplayEnd_Step;
    m_EndPhase = GP_END_VICTORY_DELAY;
}

bool GameplayEnd_Switching(void)
{
    return g_GameManager.step == GameplayEnd_Step
        && m_EndPhase == GP_END_SWITCH;
}

bool GameplayEnd_Step(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    switch (m_EndPhase) {
    case GP_END_VICTORY_DELAY:
        if (!VSyncIrq_DelayReady(120)) {
            return false;
        }
        M_BeginSwitch(GAMEPLAY_SWITCH_ENDING);
        return true;
    case GP_END_SWITCH:
        if (!VSyncIrq_WaitReady(&g_GameManager.wait)) {
            return false;
        }
        Palette_FadeStep(&g_GameManager.switch_fade, &g_Palette);
        if (g_GameManager.switch_fade.remaining > 0) {
            VSyncIrq_BeginWait(&g_GameManager.wait);
        } else {
            M_Switch();
        }
        return true;
    }
    return true;
}
