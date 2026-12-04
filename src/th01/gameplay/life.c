#include "th01/bomb.h"
#include "th01/boss.h"
#include "th01/extend.h"
#include "th01/gameplay/private.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/invincibility.h"
#include "th01/items.h"
#include "th01/miss.h"
#include "th01/orb.h"
#include "th01/palette.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/rng.h"
#include "th01/session.h"
#include "th01/shootout_lasers.h"
#include "th01/sound.h"
#include "th01/sprite.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"
#include "th01/timer.h"
#include "th01/video.h"
#include "th01/vsync_irq.h"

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

// Names the scene that the black-out requests as it ends.
static SCENE m_BlackOutScene;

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
    Orb_Put(GameManager_StageSprites(), g_Orb->left, g_Orb->top, 0);
}

static bool M_BossTick(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const BOSS_STRATEGY *const boss = GameManager_Boss();
    return boss == nullptr
        || GameManager_BossCall(boss->update, raw, host_tick);
}

static void M_LifeBegin(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    Player_Reset(g_Session.settings.difficulty);
    M_DefaultActors();
    GameInput_ResetMenu();
    GameInput_Consume(GAME_INPUT_PRESS_PAUSE);
    Hud_ScoreAndCombo();
    GameInput_DisableBomb(60);
    Stage_UpdateObstacles(GameManager_StageSprites(), true);
    const BOSS_STRATEGY *const boss = GameManager_Boss();
    const int32_t song = boss != nullptr ? boss->song : Session_GetStageGroup();
    if (!g_GameManager.bgm_started && song >= 0) {
        Sound_Load((size_t)song);
        Sound_Play();
        g_GameManager.bgm_started = true;
    }
    GameInput_ResetGame();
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
    g_GameManager.wait_for_shot = false;
    GameInput_Consume(GAME_INPUT_PRESS_SHOT);
    g_Stage.timer_initialized = true;
    Rng_Seed(g_Session.frame_rand);
    GameInput_OpenBombWindow();
    g_Stage.first_stage = false;
    m_LifePhase = GP_LIFE_FRAME_BEGIN;
}

static void M_PlayerBegin(const GAMEPLAY_LIFE_PHASE after)
{
    m_AfterPlayer = after;
    const PLAYER_SPRITES sprites = M_PlayerSprites();
    if (Player_BeginUpdate(&g_GameManager.player_bomb, &sprites)) {
        const BOMB_UPDATE result = Bomb_BeginUpdate(
            &g_GameplayAssets->miko, &g_GameplayAssets->bomb,
            (int16_t)g_Player->bomb_frame);
        if (result == BOMB_UPDATE_WAIT) {
            m_LifePhase = GP_LIFE_PLAYER_BOMB;
            return;
        }
        Player_FinishBombUpdate(
            &g_GameManager.player_bomb, &sprites, result == BOMB_UPDATE_DONE);
    }
    m_LifePhase = after;
}

// Begins game_switch_binary's black-out, after which the next scene starts.
static void M_BeginBlackOut(const SCENE scene)
{
    m_BlackOutScene = scene;
    Palette_BeginFade(
        &g_GameManager.switch_fade, &g_Palette, PALETTE_FADE_BLACK_OUT);
    VSyncIrq_BeginWait(&g_GameManager.wait);
    VSyncIrq_Mask(true);
    m_LifePhase = GP_LIFE_BLACK_OUT;
}

static void M_BeginNextStage(void)
{
    if (g_Pellets->speed < 0) {
        Pellets_SetSpeed(0);
    }
    GameManager_SyncSession();
    if (g_Session.stage_id % 5 == 4 || g_Stage.boss != BOSS_NONE) {
        Sound_Fade();
        M_BeginBlackOut(SCENE_NEXT_STAGE);
    } else {
        Orb_LeavePortal();
        Video_SelectDrawingPage(1);
        StageObjects_PutAllBackgrounds();
        Video_SelectDrawingPage(0);
        GameplayLife_BeginStage();
    }
}

static void M_RecordVictory(void)
{
    GameManager_SyncSession();
    g_Session.ending = g_Session.route == SESSION_ROUTE_MAKAI
        ? SESSION_END_MAKAI
        : SESSION_END_JIGOKU;
    if (g_Stage.score > g_Session.highest_score) {
        g_Session.highest_score = g_Stage.score;
    }
}

// Runs the first step of the life exit and returns whether the tick goes on.
static bool M_Exit(void)
{
    if (!VSyncIrq_WaitReady(&g_GameManager.wait)) {
        return false;
    }
    Video_SetScroll(0);
    g_Session.exit_rand = g_Session.frame_rand;
    Boss_ClearTestDamage();
    Player_SetBombFrame(200);
    if (g_Stage.cleared) {
        g_Stage.cleared = false;
        Player_ClearHit();
        if (g_Stage.boss != BOSS_NONE) {
            g_GameManager.wait_for_shot = true;
            g_Stage.first_stage = true;
        }
        g_Session.stage_id++;
        m_LifePhase = GP_LIFE_BONUS;
        Scene_Push(SCENE_BONUS);
        return false;
    }
    if (g_Session.lives <= 0) {
        Scene_Push(SCENE_GAME_OVER);
        return false;
    }
    Sound_Effect(SOUND_EFFECT_MISS);
    g_Session.lives--;
    Session_StoreResidentLives();
    Miss_Begin(&g_GameplayAssets->miko, GameManager_StageSprites());
    m_LifePhase = GP_LIFE_MISS;
    return true;
}

void GameplayLife_BeginStage(void)
{
    GameplayStage_Begin();
    m_LifePhase = GP_LIFE_STAGE;
}

void GameplayLife_Begin(void)
{
    m_LifePhase = GP_LIFE_BEGIN;
}

bool GameplayLife_Step(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    switch (m_LifePhase) {
    case GP_LIFE_STAGE:
        return GameplayStage_Step(raw, host_tick);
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
        if (g_Stage.boss != BOSS_NONE || !g_GameManager.wait_for_shot
            || g_GameInput->shot) {
            M_StartFrames();
        } else {
            GameManager_Sense(raw);
            M_PlayerBegin(GP_LIFE_WAIT_SHOT_DELAY);
        }
        return true;
    case GP_LIFE_WAIT_SHOT_DELAY:
        if (!VSyncIrq_DelayReady(1)) {
            return false;
        }
        Player_AdvanceBombFrame();
        m_LifePhase = GP_LIFE_WAIT_SHOT;
        return true;
    case GP_LIFE_FRAME_BEGIN:
        if (g_Player->is_hit) {
            g_Stage.timer_initialized = false;
            VSyncIrq_BeginWait(&g_GameManager.wait);
            m_LifePhase = GP_LIFE_EXIT;
            return true;
        }
        g_Session.frame_rand++;
        {
            const int32_t period =
                1800 - g_Session.lives * 200 - g_Player->remaining_bombs * 50;
            if (period != 0 && g_Session.frame_rand % (uint32_t)period == 0) {
                Pellets_SpeedRaise(1);
            }
        }
        GameManager_Sense(raw);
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
            &g_GameManager.player_bomb, &sprites, result == BOMB_UPDATE_DONE);
        m_LifePhase = m_AfterPlayer;
        return true;
    }
    case GP_LIFE_ITEMS:
        Items_UpdateAndRender(
            GameManager_StageSprites(), &g_GameplayAssets->item_font);
        g_Stage.frame++;
        Orb_AdvanceForceFrame();
        Player_AdvanceBombFrame();
        GameInput_AdvanceBombFrame();
        m_LifePhase =
            (g_Session.frame_rand & 3) == 0 ? GP_LIFE_TIMER : GP_LIFE_BOSS;
        return true;
    case GP_LIFE_TIMER:
        if (!StageTimer_TickAndPut()) {
            return false;
        }
        m_LifePhase = GP_LIFE_BOSS;
        return true;
    case GP_LIFE_BOSS:
        if (!g_GameManager.waiting) {
            Invincibility_UpdateAndRender(
                &g_GameManager.invincibility, &g_GameplayAssets->invincibility);
            g_GameManager.waiting = true;
        }
        if (!M_BossTick(raw, host_tick)) {
            return false;
        }
        g_GameManager.waiting = false;
        ShootoutLasers_UpdateAll(g_GameplayAssets->lasers);
        m_LifePhase = GP_LIFE_ORB;
        return Stage_BeginOrbComposite(
            GameManager_StageSprites(), &g_GameplayAssets->hud_font,
            g_GameplayAssets->pellets);
    case GP_LIFE_ORB:
        if (!Stage_ResumeOrbComposite(
                GameManager_StageSprites(), &g_GameplayAssets->hud_font,
                g_GameplayAssets->pellets)) {
            return false;
        }
        m_LifePhase = GP_LIFE_AFTER_ORB;
        if (g_GameInput->paused) {
            Scene_Push(SCENE_PAUSE);
            return false;
        }
        return true;
    case GP_LIFE_AFTER_ORB:
        Extend_Update();
        if (g_Stage.game_cleared) {
            M_RecordVictory();
            m_LifePhase = GP_LIFE_VICTORY_DELAY;
        } else {
            if (g_Pellets->destroy_score_delta != 0) {
                Stage_AddScore(g_Pellets->destroy_score_delta);
                Hud_ScoreAndCombo();
                Pellets_ClearDestroyScore();
            }
            m_LifePhase = GP_LIFE_FRAME_BEGIN;
        }
        return true;
    case GP_LIFE_EXIT:
        return M_Exit();
    case GP_LIFE_MISS:
        if (!Miss_Resume(
                &g_GameplayAssets->miko, GameManager_StageSprites(), 1)) {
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
        if (!VSyncIrq_DelayReady(120)) {
            return false;
        }
        M_BeginBlackOut(SCENE_ENDING);
        return true;
    case GP_LIFE_BLACK_OUT:
        if (!VSyncIrq_WaitReady(&g_GameManager.wait)) {
            return false;
        }
        Palette_FadeStep(&g_GameManager.switch_fade, &g_Palette);
        if (g_GameManager.switch_fade.remaining > 0) {
            VSyncIrq_BeginWait(&g_GameManager.wait);
            return true;
        }
        Scene_Request(m_BlackOutScene);
        return false;
    }
    return true;
}

void GameManager_Continue(void)
{
    M_BeginBlackOut(SCENE_CONTINUE);
}

void GameManager_Quit(void)
{
    M_BeginBlackOut(SCENE_TITLE);
}
