#include "th01/gameplay/life.h"

#include "th01/audio.h"
#include "th01/bomb.h"
#include "th01/bosses/boss.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/display/sprite.h"
#include "th01/display/video.h"
#include "th01/extend.h"
#include "th01/gameplay/stage.h"
#include "th01/gameplay/state.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/invincibility.h"
#include "th01/items.h"
#include "th01/miss.h"
#include "th01/orb.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/random.h"
#include "th01/scene.h"
#include "th01/session.h"
#include "th01/shootout_lasers.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"
#include "th01/timer.h"
#include "th01/wait.h"

typedef enum {
    GP_LIFE_STAGE,
    GP_LIFE_BEGIN,
    GP_LIFE_BOSS_BEGIN,
    GP_LIFE_WAIT_SHOT,
    GP_LIFE_WAIT_SHOT_DELAY,
    GP_LIFE_FRAME_BEGIN,
    GP_LIFE_PLAYER_BOMB,
    GP_LIFE_ITEMS,
    GP_LIFE_TIMER,
    GP_LIFE_BOSS,
    GP_LIFE_ORB,
    GP_LIFE_AFTER_ORB,
    GP_LIFE_EXIT,
    GP_LIFE_MISS,
    GP_LIFE_BONUS,
    GP_LIFE_VICTORY_DELAY,
    GP_LIFE_BLACK_OUT,
} GAMEPLAY_LIFE_PHASE;

static GAMEPLAY_LIFE_PHASE m_LifePhase;
static GAMEPLAY_LIFE_PHASE m_AfterPlayer;

// Names the event that the black-out notifies as it ends.
static SCENE_EVENT m_BlackOutEvent;

static PLAYER_SPRITES M_PlayerSprites(void)
{
    const GAMEPLAY_ASSETS *const a = g_GameplayAssets;
    return (PLAYER_SPRITES) {
        .miko = &a->miko,
        .miko_ac = &a->miko_ac,
        .miko_ac2 = &a->miko_ac2,
    };
}

static void M_DefaultActors(void)
{
    Sprite_PtnPut(&g_GameplayAssets->miko, 0, -1, g_Player->left, PLAYER_TOP);
    Orb_Put(Gameplay_StageSprites(), g_Orb->left, g_Orb->top, 0);
}

static bool M_BossTick(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const BOSS_STRATEGY *const boss = Gameplay_Boss();
    return boss == nullptr || Gameplay_BossCall(boss->update, raw, host_tick);
}

static void M_LifeBegin(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    Player_Reset(g_Session->settings.difficulty);
    M_DefaultActors();
    Input_ResetMenu();
    Input_Consume(GAME_INPUT_PRESS_PAUSE);
    Hud_ScoreAndCombo(g_Stage->score, g_Stage->combo);
    Input_DisableBomb(60);
    Stage_UpdateObstacles(Gameplay_StageSprites(), true);
    const BOSS_STRATEGY *const boss = Gameplay_Boss();
    const int32_t song = boss != nullptr ? boss->song : Session_GetStageGroup();
    if (!g_Gameplay.bgm_started && song >= 0) {
        Audio_LoadSong((size_t)song);
        Audio_StartSong();
        g_Gameplay.bgm_started = true;
    }
    Input_ResetGame();
    Player_ResumeInvincibility();
    if (boss != nullptr && boss->update_on_life_begin) {
        m_LifePhase = GP_LIFE_BOSS_BEGIN;
    } else {
        if (boss != nullptr && boss->begin_life != nullptr) {
            boss->begin_life();
        }
        m_LifePhase = GP_LIFE_WAIT_SHOT;
    }
    if (m_LifePhase == GP_LIFE_BOSS_BEGIN && M_BossTick(raw, host_tick)) {
        m_LifePhase = GP_LIFE_WAIT_SHOT;
    }
}

static void M_StartFrames(void)
{
    g_Gameplay.wait_for_shot = false;
    Input_Consume(GAME_INPUT_PRESS_SHOT);
    Random_Seed(g_Session->frame_rand);
    Input_OpenBombWindow();
    Stage_StartFrames();
    m_LifePhase = GP_LIFE_FRAME_BEGIN;
}

static void M_PlayerBegin(const GAMEPLAY_LIFE_PHASE after)
{
    m_AfterPlayer = after;
    const PLAYER_SPRITES sprites = M_PlayerSprites();
    if (Player_BeginUpdate(&g_Gameplay.player_bomb, &sprites)) {
        const BOMB_UPDATE result = Bomb_BeginUpdate(
            &g_GameplayAssets->miko, &g_GameplayAssets->bomb,
            (int16_t)g_Player->bomb_frame);
        if (result == BOMB_UPDATE_WAIT) {
            m_LifePhase = GP_LIFE_PLAYER_BOMB;
            return;
        }
        Player_FinishBombUpdate(
            &g_Gameplay.player_bomb, &sprites, result == BOMB_UPDATE_DONE);
    }
    m_LifePhase = after;
}

// Begins game_switch_binary's black-out, after which the next scene starts.
static void M_BeginBlackOut(const SCENE_EVENT event)
{
    m_BlackOutEvent = event;
    Palette_BeginFade(
        &g_Gameplay.switch_fade, &g_Palette, PALETTE_FADE_BLACK_OUT);
    Wait_BeginEdge(&g_Gameplay.wait);
    Wait_Mask(true);
    m_LifePhase = GP_LIFE_BLACK_OUT;
}

static void M_BeginNextStage(void)
{
    if (g_Pellets->speed < 0) {
        Pellets_SetSpeed(0);
    }
    Gameplay_SyncSession();
    if (g_Session->stage_id % 5 == 4 || g_Stage->boss != BOSS_NONE) {
        Audio_FadeSong();
        M_BeginBlackOut(SCENE_EVENT_NEXT_STAGE);
    } else {
        Orb_LeavePortal();
        Video_SelectDrawingPage(1);
        StageObjects_PutAllBackgrounds();
        Video_SelectDrawingPage(0);
        Gameplay_BeginStage();
    }
}

static void M_RecordVictory(void)
{
    Gameplay_SyncSession();
    Session_FinishStory();
    Session_RaiseHighest(g_Stage->score);
}

// Runs the first step of the life exit and returns whether the tick goes on.
static bool M_Exit(void)
{
    if (!Wait_EdgeReady(&g_Gameplay.wait)) {
        return false;
    }
    Video_SetScroll(0);
    Session_KeepExitRand();
    Player_SetBombFrame(200);
    if (g_Stage->cleared) {
        Player_ClearHit();
        if (g_Stage->boss != BOSS_NONE) {
            g_Gameplay.wait_for_shot = true;
        }
        Stage_Advance();
        Session_AdvanceStage();
        m_LifePhase = GP_LIFE_BONUS;
        Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
        return false;
    }
    if (g_Session->lives <= 0) {
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
        return false;
    }
    Audio_PlayEffect(SOUND_EFFECT_MISS);
    Session_LoseLife();
    Session_StoreResidentLives();
    Miss_Begin(&g_GameplayAssets->miko, Gameplay_StageSprites());
    m_LifePhase = GP_LIFE_MISS;
    return true;
}

void Gameplay_BeginStage(void)
{
    Gameplay_BeginStageStart();
    m_LifePhase = GP_LIFE_STAGE;
}

bool Gameplay_StepLife(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    switch (m_LifePhase) {
    case GP_LIFE_STAGE:
        switch (Gameplay_StepStageStart(raw, host_tick)) {
        case GAMEPLAY_STAGE_START_WAIT:
            return false;
        case GAMEPLAY_STAGE_START_RUNNING:
            return true;
        case GAMEPLAY_STAGE_START_DONE:
            m_LifePhase = GP_LIFE_BEGIN;
            return true;
        }
        return true;
    case GP_LIFE_BEGIN:
        M_LifeBegin(raw, host_tick);
        return true;
    case GP_LIFE_BOSS_BEGIN:
        if (!M_BossTick(raw, host_tick)) {
            return false;
        }
        m_LifePhase = GP_LIFE_WAIT_SHOT;
        return true;
    case GP_LIFE_WAIT_SHOT:
        if (g_Stage->boss != BOSS_NONE || !g_Gameplay.wait_for_shot
            || g_Input->shot) {
            M_StartFrames();
        } else {
            Gameplay_Sense(raw);
            M_PlayerBegin(GP_LIFE_WAIT_SHOT_DELAY);
        }
        return true;
    case GP_LIFE_WAIT_SHOT_DELAY:
        if (!Wait_DelayReady(1)) {
            return false;
        }
        Player_AdvanceBombFrame();
        m_LifePhase = GP_LIFE_WAIT_SHOT;
        return true;
    case GP_LIFE_FRAME_BEGIN:
        if (g_Player->is_hit) {
            Stage_EndLife();
            Wait_BeginEdge(&g_Gameplay.wait);
            m_LifePhase = GP_LIFE_EXIT;
            return true;
        }
        Session_AdvanceFrame();
        {
            const int32_t period =
                1800 - g_Session->lives * 200 - g_Player->remaining_bombs * 50;
            if (period != 0 && g_Session->frame_rand % (uint32_t)period == 0) {
                Pellets_SpeedRaise(1);
            }
        }
        Gameplay_Sense(raw);
        Player_TickInvincibility();
        M_PlayerBegin(GP_LIFE_ITEMS);
        return true;
    case GP_LIFE_PLAYER_BOMB: {
        const BOMB_UPDATE result = Bomb_ResumeUpdate();
        if (result == BOMB_UPDATE_WAIT) {
            return false;
        }
        const PLAYER_SPRITES sprites = M_PlayerSprites();
        Player_FinishBombUpdate(
            &g_Gameplay.player_bomb, &sprites, result == BOMB_UPDATE_DONE);
        m_LifePhase = m_AfterPlayer;
        return true;
    }
    case GP_LIFE_ITEMS:
        Items_UpdateAndRender(
            Gameplay_StageSprites(), &g_GameplayAssets->item_font);
        Stage_AdvanceFrame();
        Orb_AdvanceForceFrame();
        Player_AdvanceBombFrame();
        Input_AdvanceBombFrame();
        m_LifePhase =
            (g_Session->frame_rand & 3) == 0 ? GP_LIFE_TIMER : GP_LIFE_BOSS;
        return true;
    case GP_LIFE_TIMER:
        if (!StageTimer_TickAndPut()) {
            return false;
        }
        m_LifePhase = GP_LIFE_BOSS;
        return true;
    case GP_LIFE_BOSS:
        if (!g_Gameplay.waiting) {
            Invincibility_UpdateAndRender(
                &g_Gameplay.invincibility, &g_GameplayAssets->invincibility);
            g_Gameplay.waiting = true;
        }
        if (!M_BossTick(raw, host_tick)) {
            return false;
        }
        g_Gameplay.waiting = false;
        ShootoutLasers_UpdateAll(g_GameplayAssets->lasers);
        m_LifePhase = GP_LIFE_ORB;
        return Stage_BeginOrbComposite(
            Gameplay_StageSprites(), &g_GameplayAssets->hud_font,
            g_GameplayAssets->pellets);
    case GP_LIFE_ORB:
        if (!Stage_ResumeOrbComposite(
                Gameplay_StageSprites(), &g_GameplayAssets->hud_font,
                g_GameplayAssets->pellets)) {
            return false;
        }
        m_LifePhase = GP_LIFE_AFTER_ORB;
        if (g_Input->paused) {
            Scene_Notify(SCENE_EVENT_PAUSE);
            return false;
        }
        return true;
    case GP_LIFE_AFTER_ORB:
        Extend_Update();
        if (g_Stage->game_cleared) {
            M_RecordVictory();
            m_LifePhase = GP_LIFE_VICTORY_DELAY;
        } else {
            if (g_Pellets->destroy_score_delta != 0) {
                Stage_AddScore(g_Pellets->destroy_score_delta);
                Hud_ScoreAndCombo(g_Stage->score, g_Stage->combo);
                Pellets_ClearDestroyScore();
            }
            m_LifePhase = GP_LIFE_FRAME_BEGIN;
        }
        return true;
    case GP_LIFE_EXIT:
        return M_Exit();
    case GP_LIFE_MISS:
        if (!Miss_Resume(&g_GameplayAssets->miko, Gameplay_StageSprites(), 1)) {
            return false;
        }
        Player_ClearHit();
        Player_GrantInvincibility(150);
        m_LifePhase = GP_LIFE_BEGIN;
        return true;
    case GP_LIFE_BONUS:
        M_BeginNextStage();
        return true;
    case GP_LIFE_VICTORY_DELAY:
        if (!Wait_DelayReady(120)) {
            return false;
        }
        M_BeginBlackOut(SCENE_EVENT_GAME_CLEAR);
        return true;
    case GP_LIFE_BLACK_OUT:
        if (!Wait_EdgeReady(&g_Gameplay.wait)) {
            return false;
        }
        Palette_FadeStep(&g_Gameplay.switch_fade, &g_Palette);
        if (g_Gameplay.switch_fade.remaining > 0) {
            Wait_BeginEdge(&g_Gameplay.wait);
            return true;
        }
        Scene_Notify(m_BlackOutEvent);
        return false;
    }
    return true;
}

void Gameplay_Continue(void)
{
    M_BeginBlackOut(SCENE_EVENT_CONTINUE);
}

void Gameplay_Quit(void)
{
    M_BeginBlackOut(SCENE_EVENT_ABORT_GAME);
}
