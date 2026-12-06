#include "th01/gameplay.h"

#include "th01/assets/loaders/gameplay.h"
#include "th01/audio.h"
#include "th01/bomb.h"
#include "th01/bosses/boss.h"
#include "th01/bosses/entity.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/display/sprite.h"
#include "th01/display/text.h"
#include "th01/display/video.h"
#include "th01/extend.h"
#include "th01/hud.h"
#include "th01/hud_hp.h"
#include "th01/input.h"
#include "th01/invincibility.h"
#include "th01/items.h"
#include "th01/miss.h"
#include "th01/missiles.h"
#include "th01/orb.h"
#include "th01/particles.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/random.h"
#include "th01/scene.h"
#include "th01/session.h"
#include "th01/shootout_lasers.h"
#include "th01/shots.h"
#include "th01/stage.h"
#include "th01/stage_group.h"
#include "th01/stage_objects.h"
#include "th01/stage_timer.h"
#include "th01/wait.h"

#include "core/base/assert.h"

#include <string.h>

// The run's state.
typedef struct {
    VSYNC_WAIT wait;
    bool wait_for_shot;
    bool boss_stage;
    bool waiting;
    bool bgm_started;
    PALETTE_FADE switch_fade;
    PLAYER_BOMB_CONTINUATION player_bomb;
    INVINCIBILITY invincibility;
} GAMEPLAY;

// What one step of the stage start tells the life: WAIT ends the tick;
// RUNNING and DONE let it go on, and DONE means the life begins next.
typedef enum {
    GAMEPLAY_STAGE_START_WAIT,
    GAMEPLAY_STAGE_START_RUNNING,
    GAMEPLAY_STAGE_START_DONE,
} GAMEPLAY_STAGE_START;

typedef enum {
    GP_STAGE_BEGIN,
    GP_STAGE_BOSS_SETUP,
    GP_STAGE_FINAL_ENTRANCE,
    GP_STAGE_OBJECT_ENTRANCE,
    GP_STAGE_TITLE,
    GP_STAGE_LABEL,
    GP_STAGE_NUMBER,
} GAMEPLAY_STAGE_PHASE;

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

static GAMEPLAY m_Gameplay;
static const GAMEPLAY_ASSETS *m_Assets;
static GAMEPLAY_STAGE_PHASE m_StagePhase;
static uint8_t m_TitleFrame;
static GAMEPLAY_LIFE_PHASE m_LifePhase;
static GAMEPLAY_LIFE_PHASE m_AfterPlayer;

// Names the event that the black-out notifies as it ends.
static SCENE_EVENT m_BlackOutEvent;

const PTN *Gameplay_StageSprites(void)
{
    const GAMEPLAY_ASSETS *const a = m_Assets;
    return m_Gameplay.boss_stage ? &a->boss_stage : &a->stage;
}

void Gameplay_SyncSession(void)
{
    Session_Store(g_Stage->score, g_Player->remaining_bombs, g_Pellets->speed);
}

// Returns the strategy of the boss of the stage, or nullptr without a boss.
static const BOSS_STRATEGY *M_Boss(void)
{
    const BOSS boss = g_Stage->boss;
    return boss == BOSS_NONE ? nullptr : BossStrategy_Get(boss);
}

// Returns the loaded assets of the boss of the stage.
static const void *M_BossAssets(void)
{
    return m_Assets->bosses[g_Stage->boss];
}

// Returns the boss context.
static BOSS_CONTEXT M_BossContext(
    const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const GAMEPLAY_ASSETS *const a = m_Assets;
    return (BOSS_CONTEXT) {
        .miko = &a->miko,
        .stage = Gameplay_StageSprites(),
        .raw = raw,
        .host_tick = host_tick,
    };
}

// Calls call with the boss assets and a fresh context and returns its result.
static bool M_BossCall(
    bool (*const call)(const void *assets, const BOSS_CONTEXT *ctx),
    const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const BOSS_CONTEXT ctx = M_BossContext(raw, host_tick);
    return call(M_BossAssets(), &ctx);
}

// Copies video page from to video page to.
static void M_CopyPage(const int32_t from, const int32_t to)
{
    memcpy(g_Video->pages[to], g_Video->pages[from], VIDEO_PAGE_SIZE);
}

void Gameplay_Sense(const INPUT_SAMPLE *const raw)
{
    if (Input_SenseGame(raw, false)) {
        Player_Hit();
    }
}

void Gameplay_Draw(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color, const DRAW_TEXT_WEIGHT weight, const bool clear)
{
    const DRAW_TEXT_STYLE style = {
        .weight = weight,
        .clear_background = clear,
    };
    Draw_Text(&m_Assets->menu_font, text, left, top, color, &style);
}

static void M_BossSetup(const uint64_t host_tick)
{
    const BOSS_STRATEGY *const boss = M_Boss();
    if (boss == nullptr) {
        Boss_Deselect();
        return;
    }
    const BOSS_CONTEXT ctx = M_BossContext(nullptr, host_tick);
    boss->setup(M_BossAssets(), &ctx);
    if (boss->resume_setup == nullptr) {
        Boss_AnnounceSetup();
    }
}

static void M_Line(const char *const text)
{
    const DRAW_TEXT_GLYPH *glyphs[5];
    int32_t count = 0;
    for (; text[count] != '\0'; count++) {
        ASSERT(count < 5);
        glyphs[count] =
            Draw_FindGlyph(&m_Assets->menu_font, (uint8_t)text[count]);
    }
    Text_PutLine16(glyphs, count, TRAM_RED, TRAM_BLACK);
    Text_FillAttributes(0, 21, TRAM_COLUMNS - 1, TRAM_ROWS - 1, TRAM_BLACK);
}

static void M_TitleChar(void)
{
    const uint32_t chars[] = { 0x6771, 0x65b9, 0x2605, 0x9748, 0x7570, 0x4f1d };
    Audio_PlayEffect(SOUND_EFFECT_TITLE_TEXT);
    Text_PutKanji16Reverse(
        Draw_FindGlyph(&m_Assets->menu_font, chars[m_TitleFrame]));
}

static void M_StageBackground(void)
{
    const GAMEPLAY_ASSETS *const a = m_Assets;
    const BOSS_STRATEGY *const boss = M_Boss();
    const PI_IMAGE *const background =
        boss != nullptr && boss->background != nullptr
        ? boss->background(M_BossAssets())
        : &a->backgrounds[Session_GetStageGroup()];
    Video_SelectDrawingPage(0);
    if (g_Stage->first_stage) {
        memcpy(g_Video->pages[0], background->pixels, VIDEO_PAGE_SIZE);
        PALETTE stage;
        Palette_Import(&stage, background->palette);
        Palette_SetStage(&stage);
        Palette_Set(g_StagePalette);
        M_CopyPage(0, 1);
    } else {
        M_CopyPage(1, 0);
        Sprite_PtnPut(&a->miko, 0, -1, g_Player->left, PLAYER_TOP);
    }
    StageGroup_BeginStage(
        g_Session->stage_id, g_Stage->first_stage, Gameplay_StageSprites());
    m_StagePhase = GP_STAGE_OBJECT_ENTRANCE;
}

static void M_StageBegin(const uint64_t host_tick)
{
    Pellets_EraseAndResetMoving();
    Shots_EraseAndReset();
    const int16_t stage = g_Session->stage_id;
    m_Gameplay.boss_stage = stage % 5 == 4;
    const bool makai = g_Session->route == SESSION_ROUTE_MAKAI;
    Stage_Enter(
        stage == 4 //
            ? BOSS_SINGYOKU
            : stage == 9 //
                ? (makai ? BOSS_YUUGENMAGAN : BOSS_MIMA)
                : stage == 14 //
                    ? (makai ? BOSS_ELIS : BOSS_KIKURI)
                    : stage == 19 //
                        ? (makai ? BOSS_SARIEL : BOSS_KONNGARA)
                        : BOSS_NONE);
    Hud_Load(&m_Assets->hud, Gameplay_StageSprites(), &m_Assets->hud_font);
    Player_EndInvincibility();
    M_BossSetup(host_tick);
    if (m_Gameplay.boss_stage) {
        Stage_MarkFirstStage();
        Items_Reset();
    }
    const BOSS_STRATEGY *const boss = M_Boss();
    if (boss != nullptr && boss->resume_setup != nullptr) {
        m_StagePhase = GP_STAGE_BOSS_SETUP;
    } else if (boss != nullptr && boss->begin_entrance != nullptr) {
        boss->begin_entrance(M_BossAssets());
        m_StagePhase = GP_STAGE_FINAL_ENTRANCE;
    } else {
        M_StageBackground();
    }
}

static void M_StageReady(void)
{
    StageTimer_Redraw(
        g_Stage->first_stage, g_Stage->timer_initialized, g_Session->route,
        g_Stage->score, g_Stage->combo);
    Orb_LeavePortal();
    Player_SetBombFrame(0);
    Orb_ResetFlight();
    if (g_Session->stage_id % 5 == 0 || m_Gameplay.boss_stage) {
        Player_Center();
    }
    Player_StopActions();
    Stage_Ready();
}

// Enters the stage start at its first step.
static void M_BeginStageStart(void)
{
    m_StagePhase = GP_STAGE_BEGIN;
}

// Runs one step of the stage start: the stage and boss setup, the
// entrances and the stage title.
static GAMEPLAY_STAGE_START M_StepStageStart(
    const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    switch (m_StagePhase) {
    case GP_STAGE_BEGIN:
        M_StageBegin(host_tick);
        return GAMEPLAY_STAGE_START_RUNNING;
    case GP_STAGE_BOSS_SETUP:
        if (!M_BossCall(M_Boss()->resume_setup, nullptr, host_tick)) {
            return GAMEPLAY_STAGE_START_WAIT;
        }
        Boss_AnnounceSetup();
        M_StageBackground();
        return GAMEPLAY_STAGE_START_RUNNING;
    case GP_STAGE_FINAL_ENTRANCE:
        if (!M_BossCall(M_Boss()->resume_entrance, nullptr, host_tick)) {
            return GAMEPLAY_STAGE_START_WAIT;
        }
        M_StageReady();
        return GAMEPLAY_STAGE_START_DONE;
    case GP_STAGE_OBJECT_ENTRANCE:
        if (!StageObjects_ResumeEntrance(Gameplay_StageSprites())) {
            return GAMEPLAY_STAGE_START_WAIT;
        }
        if (g_Stage->first_stage) {
            M_CopyPage(0, 1);
        } else {
            StageObjects_CopyToBackground();
            Sprite_PtnPut(&m_Assets->miko, 0, -1, g_Player->left, PLAYER_TOP);
            Items_Render(Gameplay_StageSprites());
        }
        if (M_Boss() != nullptr && M_Boss()->finish_entrance != nullptr) {
            M_Boss()->finish_entrance();
        }
        m_TitleFrame = 0;
        if (g_Session->stage_id % 5 == 0 || m_Gameplay.boss_stage) {
            M_TitleChar();
            m_StagePhase = GP_STAGE_TITLE;
        } else {
            M_Line("STAGE");
            m_StagePhase = GP_STAGE_LABEL;
        }
        return GAMEPLAY_STAGE_START_RUNNING;
    case GP_STAGE_TITLE:
        if (!Wait_DelayReady(8)) {
            return GAMEPLAY_STAGE_START_WAIT;
        }
        if (++m_TitleFrame < 6) {
            M_TitleChar();
        } else {
            M_Line("STAGE");
            m_StagePhase = GP_STAGE_LABEL;
        }
        return GAMEPLAY_STAGE_START_RUNNING;
    case GP_STAGE_LABEL:
        if (!Wait_DelayReady(35)) {
            return GAMEPLAY_STAGE_START_WAIT;
        }
        {
            const uint32_t number = (uint32_t)(g_Session->stage_id + 1);
            const DRAW_TEXT_GLYPH *glyphs[] = {
                Draw_FindGlyph(&m_Assets->menu_font, '0' + number / 10),
                Draw_FindGlyph(&m_Assets->menu_font, '0' + number % 10),
            };
            Text_PutLine16(glyphs, 2, TRAM_RED, TRAM_BLACK);
        }
        m_StagePhase = GP_STAGE_NUMBER;
        return GAMEPLAY_STAGE_START_RUNNING;
    case GP_STAGE_NUMBER:
        if (!Wait_DelayReady(35)) {
            return GAMEPLAY_STAGE_START_WAIT;
        }
        Text_Clear();
        M_StageReady();
        return GAMEPLAY_STAGE_START_DONE;
    }
    return GAMEPLAY_STAGE_START_RUNNING;
}

static PLAYER_SPRITES M_PlayerSprites(void)
{
    const GAMEPLAY_ASSETS *const a = m_Assets;
    return (PLAYER_SPRITES) {
        .miko = &a->miko,
        .miko_ac = &a->miko_ac,
        .miko_ac2 = &a->miko_ac2,
    };
}

static void M_DefaultActors(void)
{
    Sprite_PtnPut(&m_Assets->miko, 0, -1, g_Player->left, PLAYER_TOP);
    Orb_Put(Gameplay_StageSprites(), g_Orb->left, g_Orb->top, 0);
}

static bool M_BossTick(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const BOSS_STRATEGY *const boss = M_Boss();
    return boss == nullptr || M_BossCall(boss->update, raw, host_tick);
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
    const BOSS_STRATEGY *const boss = M_Boss();
    const int32_t song = boss != nullptr ? boss->song : Session_GetStageGroup();
    if (!m_Gameplay.bgm_started && song >= 0) {
        Audio_LoadSong((size_t)song);
        Audio_StartSong();
        m_Gameplay.bgm_started = true;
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
    m_Gameplay.wait_for_shot = false;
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
    if (Player_BeginUpdate(&m_Gameplay.player_bomb, &sprites)) {
        const BOMB_UPDATE result = Bomb_BeginUpdate(
            &m_Assets->miko, &m_Assets->bomb, (int16_t)g_Player->bomb_frame);
        if (result == BOMB_UPDATE_WAIT) {
            m_LifePhase = GP_LIFE_PLAYER_BOMB;
            return;
        }
        Player_FinishBombUpdate(
            &m_Gameplay.player_bomb, &sprites, result == BOMB_UPDATE_DONE);
    }
    m_LifePhase = after;
}

// Begins game_switch_binary's black-out, after which the next scene starts.
static void M_BeginBlackOut(const SCENE_EVENT event)
{
    m_BlackOutEvent = event;
    Palette_BeginFade(&m_Gameplay.switch_fade, PALETTE_FADE_BLACK_OUT);
    Wait_BeginEdge(&m_Gameplay.wait);
    Wait_Mask(true);
    m_LifePhase = GP_LIFE_BLACK_OUT;
}

// Enters the stage start, which the life steps run before the life begins.
static void M_BeginStage(void)
{
    M_BeginStageStart();
    m_LifePhase = GP_LIFE_STAGE;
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
        M_BeginStage();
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
    if (!Wait_EdgeReady(&m_Gameplay.wait)) {
        return false;
    }
    Video_SetScroll(0);
    Session_KeepExitRand();
    Player_SetBombFrame(200);
    if (g_Stage->cleared) {
        Player_ClearHit();
        if (g_Stage->boss != BOSS_NONE) {
            m_Gameplay.wait_for_shot = true;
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
    Miss_Begin(&m_Assets->miko, Gameplay_StageSprites());
    m_LifePhase = GP_LIFE_MISS;
    return true;
}

// Runs one step of the life and returns whether the tick goes on.
static bool M_StepLife(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    switch (m_LifePhase) {
    case GP_LIFE_STAGE:
        switch (M_StepStageStart(raw, host_tick)) {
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
        if (g_Stage->boss != BOSS_NONE || !m_Gameplay.wait_for_shot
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
            Wait_BeginEdge(&m_Gameplay.wait);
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
            &m_Gameplay.player_bomb, &sprites, result == BOMB_UPDATE_DONE);
        m_LifePhase = m_AfterPlayer;
        return true;
    }
    case GP_LIFE_ITEMS:
        Items_UpdateAndRender(Gameplay_StageSprites(), &m_Assets->item_font);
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
        if (!m_Gameplay.waiting) {
            Invincibility_UpdateAndRender(
                &m_Gameplay.invincibility, &m_Assets->invincibility);
            m_Gameplay.waiting = true;
        }
        if (!M_BossTick(raw, host_tick)) {
            return false;
        }
        m_Gameplay.waiting = false;
        ShootoutLasers_UpdateAll(m_Assets->lasers);
        m_LifePhase = GP_LIFE_ORB;
        return Stage_BeginOrbComposite(
            Gameplay_StageSprites(), &m_Assets->hud_font, m_Assets->pellets);
    case GP_LIFE_ORB:
        if (!Stage_ResumeOrbComposite(
                Gameplay_StageSprites(), &m_Assets->hud_font,
                m_Assets->pellets)) {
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
        if (!Miss_Resume(&m_Assets->miko, Gameplay_StageSprites(), 1)) {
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
        if (!Wait_EdgeReady(&m_Gameplay.wait)) {
            return false;
        }
        Palette_FadeStep(&m_Gameplay.switch_fade);
        if (m_Gameplay.switch_fade.remaining > 0) {
            Wait_BeginEdge(&m_Gameplay.wait);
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

static void M_Run(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    while (M_StepLife(raw, host_tick)) {}
}

void Gameplay_Init(
    const ALLOCATOR *const allocator, const GAMEPLAY_ASSETS *const assets)
{
    m_Assets = assets;
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    Stage_Leave();
    m_Gameplay.wait_for_shot = true;
    M_BeginStage();
    StageObjects_Prepare(allocator);
    Hud_Init(allocator);
    HudHp_Init(allocator);
    Text_InitRam();
    Palette_Init();
    Hud_Load(&assets->hud, Gameplay_StageSprites(), &assets->hud_font);
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    Stage_Leave();
    m_Gameplay.wait_for_shot = true;
    M_BeginStage();
    Palette_Init();
    Palette_SetStage(&(const PALETTE) {});
    Boss_Init();
    Player_Init();
    Orb_Init();
    Shots_Init();
    Pellets_Init();
    StageObjects_Clear();
    Stage_Init();
    Items_Init();
    Missiles_Init();
    ShootoutLasers_Init();
    Particles_Reset();
    Bomb_Init();
    Miss_Init();
    StageGroup_Init();
    Bonus_Init();
    Hud_Reset();
    HudHp_Reset();
    Input_Init();
    StageTimer_Init();
    Wait_BeginProgram();
    Text_Clear();
    Text_SetVisible(true);
    BossEntity_Init();
    for (BOSS boss = BOSS_SINGYOKU; boss < BOSS_COUNT; boss++) {
        BossStrategy_Get(boss)->init();
    }
    Session_ShowTableHighScore();
    Player_SetBombs(g_Session->bombs);
    Player_Center();
    Pellets_SetSpeed(g_Session->pellet_speed);
    Session_StoreResidentLives();
    Extend_Reset(g_Session->score);
    Random_Seed(g_Session->frame_rand);
    Stage_BeginRun(g_Session->score, (uint8_t)(Random_U15() % 60));
    m_Gameplay.boss_stage = g_Session->stage_id % 5 == 4;
    StageGroup_Activate(&m_Assets->groups[Session_GetStageGroup()]);
    Video_SelectDrawingPage(0);
    Video_SelectVisiblePage(0);
    Video_SetScroll(0);
    Video_Clear(0);
    Hud_Load(&m_Assets->hud, Gameplay_StageSprites(), &m_Assets->hud_font);
}

void Gameplay_Begin(
    const bool keep_music, const INPUT_SAMPLE *const raw,
    const uint64_t host_tick)
{
    Gameplay_Reset();
    if (keep_music) {
        m_Gameplay.bgm_started = true;
    } else {
        Audio_LoadSong(11);
        Audio_StartSong();
    }
    M_Run(raw, host_tick);
}

void Gameplay_Update(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    M_Run(raw, host_tick);
}

void Gameplay_Shutdown(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    Stage_Leave();
    m_Assets = nullptr;
}
