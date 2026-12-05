#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th01/th01_assets.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/boss/boss.c"
#include "th01/game_manager.c"
#include "th01/gameplay/life.c"
#include "th01/gameplay/stage.c"
#include "th01/hud.c"
#include "th01/hud_hp.c"
#include "th01/miss.c"
#include "th01/music.c"
#include "th01/orb.c"
#include "th01/orb.h"
#include "th01/pellets.c"
#include "th01/pellets.h"
#include "th01/player.c"
#include "th01/player.h"
#include "th01/rng.h"
#include "th01/scenes/bonus.h"
#include "th01/scenes/game_over.c"
#include "th01/scenes/gameplay.h"
#include "th01/scenes/pause.h"
#include "th01/score.c"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shots.h"
#include "th01/sound.c"
#include "th01/stage.c"
#include "th01/stage_group.c"
#include "th01/timer.c"

#include "core/audio.h"
#include "core/audio/backend.h"
#include "core/base/arena.h"
#include "core/base/memory.h"

#include <SDL3/SDL.h>
#include <string.h>

typedef struct {
    ARENA arena;
    GAMEPLAY_ASSETS *assets;
} FIXTURE;

static PROGRAM_TICK m_ProgramTick;
const PROGRAM_TICK *const g_Tick = &m_ProgramTick;

static PROGRAM_ASSETS m_ProgramAssets;
const PROGRAM_ASSETS *const g_Assets = &m_ProgramAssets;

static RESULT M_BeginNothing(const SCENE from)
{
    return OK;
}

// Leaves the fixture's gameplay as it is at the start, and begins it as
// th01 does after a switch.
static RESULT M_BeginGameplay(const SCENE from)
{
    return from == SCENE_NONE ? OK : g_SceneGameplay.begin(from);
}

static void M_UpdateGameplay(void)
{
    GameManager_Update(g_Tick->raw, g_Tick->host_tick);
}

static void M_EndGameplay(const SCENE next)
{
    g_SceneGameplay.end(next);
}

// Score registration finishes in its first tick.
static void M_UpdateScoreEntry(void)
{
    Scene_Notify(SCENE_EVENT_DONE);
}

static const SCENE_STRATEGY m_Gameplay = {
    .begin = M_BeginGameplay,
    .update = M_UpdateGameplay,
    .end = M_EndGameplay,
};

static const SCENE_STRATEGY m_ScoreEntry = {
    .begin = M_BeginNothing,
    .update = M_UpdateScoreEntry,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = &m_Gameplay,
    [SCENE_CONTINUE] = &g_SceneGameplayAgain,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_BONUS] = &g_SceneBonus,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_SCORE_ENTRY] = &m_ScoreEntry,
};

static const SCENE_EDGE m_GameplayEdges[] = {
    { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
    { .on = SCENE_EVENT_STAGE_CLEAR, .push = SCENE_BONUS },
    { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
    { .on = SCENE_EVENT_CONTINUE, .switch_to = SCENE_CONTINUE },
};

static const SCENE_EDGE m_ContinueEdges[] = {
    { .on = SCENE_EVENT_CONTINUE, .switch_to = SCENE_GAMEPLAY },
};

static const SCENE_EDGE m_GameOverEdges[] = {
    { .on = SCENE_EVENT_ENTER_SCORE, .push = SCENE_SCORE_ENTRY },
    { .on = SCENE_EVENT_DONE, .pop = true },
};

static const SCENE_EDGE m_PauseEdges[] = {
    { .on = SCENE_EVENT_RESUME_GAME, .pop = true },
    { .on = SCENE_EVENT_ABORT_GAME, .pop = true },
};

static const SCENE_EDGE m_DoneEdges[] = {
    { .on = SCENE_EVENT_DONE, .pop = true },
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = { m_GameplayEdges, ARRAY_SIZE(m_GameplayEdges) },
    [SCENE_CONTINUE] = { m_ContinueEdges, ARRAY_SIZE(m_ContinueEdges) },
    [SCENE_PAUSE] = { m_PauseEdges, ARRAY_SIZE(m_PauseEdges) },
    [SCENE_BONUS] = { m_DoneEdges, ARRAY_SIZE(m_DoneEdges) },
    [SCENE_GAME_OVER] = { m_GameOverEdges, ARRAY_SIZE(m_GameOverEdges) },
    [SCENE_SCORE_ENTRY] = { m_DoneEdges, ARRAY_SIZE(m_DoneEdges) },
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

// Runs the scenes for one host tick.
static void M_Tick(
    const INPUT_SAMPLE *const raw, const bool reference_edge,
    const uint64_t host_tick)
{
    m_ProgramTick.raw = raw;
    m_ProgramTick.reference_edge = reference_edge;
    m_ProgramTick.host_tick = host_tick;
    if (reference_edge) {
        Wait_VSync();
    }
    SceneStrategy_Update(true);
    Scene_Apply();
}

static bool M_InGameOver(const M_PHASE phase)
{
    return SceneTest_Top() == SCENE_GAME_OVER && m_GameOver.phase == phase;
}

static bool M_InStage(const GAMEPLAY_STAGE_PHASE phase)
{
    return m_LifePhase == GP_LIFE_STAGE && m_StagePhase == phase;
}

static bool M_InLife(const GAMEPLAY_LIFE_PHASE phase)
{
    return m_LifePhase == phase;
}

static void M_EnterLife(const GAMEPLAY_LIFE_PHASE phase)
{
    m_LifePhase = phase;
}

// Renders a while and reports whether an effect sounded.
static bool M_EffectSounds(void)
{
    MDRV_FRAME frames[2400];
    Mdrv_Render(m_Driver, frames, 2400);
    for (size_t i = 0; i < 2400; i++) {
        if (frames[i].effects[0] != 0 || frames[i].effects[1] != 0) {
            return true;
        }
    }
    return false;
}

static void M_Init(FIXTURE *const f)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    Arena_Init(&f->arena, "gameplay", 8 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&f->arena);
    Video_Init(a);
    Session_Init();
    TestSession_Edit()->lives = 4;
    TestSession_Edit()->bombs = 1;
    TestSession_Edit()->settings.difficulty = 1;
    TestSession_Edit()->settings.bombs = 1;
    TestSession_Edit()->settings.lives_extra = 2;
    TestSession_Edit()->settings.music = SETTINGS_MUSIC_FM;
    m_ProgramAssets.gameplay = *Th01TestAssets_Create(a);
    f->assets = &m_ProgramAssets.gameplay;
    Wait_BeginApplication();
    GameManager_Init(a, f->assets);
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    Scene_Init(&m_Flow);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(m_Hud.numbers != nullptr);
    CHECK(Result_Log(
        Music_Init(
            a, f->assets->songs, GAMEPLAY_SONG_COUNT, &f->assets->effects),
        LOG_LEVEL_ERROR));

    GameManager_Reset();
    Wait_BeginApplication();
    StageObjects_InitPrepared(
        &f->assets->groups[0].layouts, 0, true, &f->assets->stage);
    Orb_ResetFlight();
    m_Timer.time = 1000;
    M_EnterLife(GP_LIFE_FRAME_BEGIN);
    Stage_StartFrames();
    g_GameManager.invincibility.frame[0] = 255;
}

TEST(ordinary_loop_consumes_real_input_and_suspends_after_motion)
{
    FIXTURE f;
    M_Init(&f);

    const size_t used = f.arena.used;
    INPUT_SAMPLE raw = { .right = true, .shot = true };
    M_Tick(&raw, false, 1);
    CHECK_EQ_INT(g_Session->frame_rand, 1);
    CHECK_EQ_INT(g_Stage->frame, 1);
    CHECK_EQ_INT(m_Orb.force_frame, 1);
    CHECK_EQ_INT(m_Player.left, 308);
    CHECK_EQ_INT(m_Orb.left, 596);
    CHECK(M_InLife(GP_LIFE_ORB));
    const PLAYER player = m_Player;
    const ORB orb = m_Orb;
    const uint32_t rng = g_Rng;
    M_Tick(&raw, false, 2);
    CHECK_EQ_INT(memcmp(&player, &m_Player, sizeof(player)), 0);
    CHECK_EQ_INT(memcmp(&orb, &m_Orb, sizeof(orb)), 0);
    CHECK_EQ_INT(g_Rng, rng);
    M_Tick(&raw, true, 3);
    CHECK_EQ_INT(g_Session->frame_rand, 2);
    CHECK_EQ_INT(g_Stage->frame, 2);
    CHECK_EQ_INT(m_Orb.force_frame, 2);
    M_Tick(&raw, true, 4);
    CHECK(g_Shots->slots[0].moving);
    CHECK(M_EffectSounds());
    CHECK_EQ_INT(f.arena.used, used);
    Arena_Free(&f.arena);
}

TEST(hurry_wait_freezes_the_remaining_iteration_prefix)
{
    FIXTURE f;
    M_Init(&f);

    TestSession_Edit()->frame_rand = 3;
    m_Timer.time = 2;
    m_Player.invincibility_time = 2;
    INPUT_SAMPLE raw = {};
    M_Tick(&raw, false, 1);
    CHECK(M_InLife(GP_LIFE_TIMER));
    CHECK_EQ_INT(m_Timer.phase, STAGE_TIMER_WAIT_HURRY);
    CHECK_EQ_INT(g_Stage->frame, 1);
    CHECK_EQ_INT(m_Player.invincibility_time, 1);
    CHECK_EQ_INT(m_Orb.left, 600);
    const uint32_t rng = g_Rng;
    const PLAYER player = m_Player;
    for (uint64_t i = 2; i < 12; i++) {
        M_Tick(&raw, false, i);
        CHECK_EQ_INT(g_Stage->frame, 1);
        CHECK_EQ_INT(g_Session->frame_rand, 4);
        CHECK_EQ_INT(g_Rng, rng);
        CHECK_EQ_INT(memcmp(&player, &m_Player, sizeof(player)), 0);
    }
    Arena_Free(&f.arena);
}

TEST(real_shot_boundary_advances_player_before_timer_and_rng_seed)
{
    FIXTURE f;
    M_Init(&f);

    M_EnterLife(GP_LIFE_WAIT_SHOT);
    g_GameManager.wait_for_shot = true;
    Stage_EndLife();
    GameInput_Init();
    TestSession_Edit()->frame_rand = 42;
    INPUT_SAMPLE raw = { .shot = true, .left = true };
    M_Tick(&raw, false, 1);
    CHECK(M_InLife(GP_LIFE_WAIT_SHOT_DELAY));
    CHECK_EQ_INT(m_Player.left, 300);
    CHECK(!g_Stage->timer_initialized);
    CHECK_EQ_INT(g_Session->frame_rand, 42);
    M_Tick(&raw, true, 2);
    CHECK(g_Stage->timer_initialized);
    CHECK(!g_GameManager.wait_for_shot);
    CHECK_EQ_INT(g_Stage->frame, 1);
    CHECK_EQ_INT(g_Session->frame_rand, 43);
    CHECK_EQ_INT(m_Player.bomb_frame, 2);
    Arena_Free(&f.arena);
}

TEST(stage_clear_beats_miss_and_starts_real_bonus)
{
    FIXTURE f;
    M_Init(&f);

    BONUS_STAGE_ASSETS stage = {};
    f.assets->bonus = &stage;
    M_EnterLife(GP_LIFE_FRAME_BEGIN);
    m_Player.is_hit = true;
    Stage_Clear();
    TestSession_Edit()->lives = 0;
    m_Timer.time = 500;
    INPUT_SAMPLE raw = {};
    M_Tick(&raw, false, 1);
    CHECK(M_InLife(GP_LIFE_EXIT));
    M_Tick(&raw, true, 2);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_BONUS);
    CHECK_EQ_INT(g_Session->stage_id, 1);
    CHECK_EQ_INT(g_Session->lives, 0);
    CHECK(!m_Player.is_hit);
    CHECK_EQ_INT(m_Miss.phase, MISS_DONE);
    Arena_Free(&f.arena);
}

TEST(victory_handoff_keeps_destroy_points_uncommitted)
{
    FIXTURE f;
    M_Init(&f);

    M_EnterLife(GP_LIFE_AFTER_ORB);
    Stage_FinishGame();
    Stage_BeginRun(1000, g_Stage->flip_cycle);
    m_Pellets.destroy_score_delta = 70;
    TestSession_Edit()->route = SESSION_ROUTE_JIGOKU;
    INPUT_SAMPLE raw = {};
    M_Tick(&raw, false, 1);
    CHECK(M_InLife(GP_LIFE_VICTORY_DELAY));
    CHECK_EQ_INT(g_Session->score, 1000);
    CHECK_EQ_INT(g_Session->highest_score, 1000);
    CHECK_EQ_INT(g_Session->ending, SESSION_END_JIGOKU);
    for (uint64_t tick = 2; tick < 121; tick++) {
        M_Tick(&raw, true, tick);
    }
    M_Tick(&raw, true, 121);
    CHECK(M_InLife(GP_LIFE_BLACK_OUT));
    const int16_t count1 = g_WaitVSync->count1;
    for (uint64_t tick = 122; tick < 137; tick++) {
        M_Tick(&raw, true, tick);
    }
    CHECK_EQ_INT(g_WaitVSync->count1, count1);
    CHECK_EQ_INT(g_GameManager.switch_fade.remaining, 1);
    M_Tick(&raw, true, 137);
    CHECK_EQ_INT(g_GameManager.switch_fade.remaining, 0);
    CHECK_EQ_INT(m_Pellets.destroy_score_delta, 70);
    CHECK_EQ_INT(g_Stage->score, 1000);
    Arena_Free(&f.arena);
}

TEST(miss_clears_debug_damage_without_losing_active_boss_state)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->stage_id = 4;
    g_GameManager.boss_stage = true;
    Stage_Enter(BOSS_SINGYOKU);
    BossStrategy_Get(BOSS_SINGYOKU)
        ->setup(f.assets->bosses[BOSS_SINGYOKU], &(BOSS_CONTEXT) {});
    BOSS_STATE *const boss = (*g_Boss);
    const BOSS_STATE state = *boss;
    M_EnterLife(GP_LIFE_EXIT);
    Wait_BeginEdge(&g_GameManager.wait);
    m_Player.is_hit = true;
    m_TestDamage = true;
    const INPUT_SAMPLE raw = {};
    M_Tick(&raw, true, 1);
    CHECK(M_InLife(GP_LIFE_MISS));
    CHECK(!m_TestDamage);
    CHECK_EQ_INT(g_Session->lives, 3);
    CHECK((*g_Boss) == boss);
    CHECK(memcmp((*g_Boss), &state, sizeof(state)) == 0);
    Arena_Free(&f.arena);
}

TEST(real_card_consumer_runs_bonus_and_reuses_stage_storage)
{
    FIXTURE f;
    M_Init(&f);

    BONUS_STAGE_ASSETS bonus = {};
    f.assets->bonus = &bonus;
    f.arena.capacity = f.arena.used;
    const STAGE_CARD *const cards = g_StageObjects->cards;
    const STAGE_OBSTACLE *const obstacles = g_StageObjects->obstacles;
    INPUT_SAMPLE raw = {};
    uint64_t tick = 0;
    for (int16_t stage = 0; stage < 3; stage++) {
        CHECK_EQ_INT(g_Session->stage_id, stage);
        m_Orb.left = g_StageObjects->cards[0].left;
        m_Orb.top = g_StageObjects->cards[0].top;
        Stage_HitTestCards();
        CHECK_EQ_INT(g_StageObjects->cards[0].flag, STAGE_CARD_FLIPPING);
        CHECK(g_Stage->score > 0);
        for (int32_t i = 0; i < 30; i++) {
            Stage_UpdateCards(&f.assets->stage, &f.assets->hud_font);
        }
        CHECK(g_Stage->cleared);
        CHECK(m_Player.is_hit);
        bool entered_bonus = false;
        for (int32_t i = 0; i < 1000; i++) {
            raw.shot = i % 20 < 10;
            M_Tick(&raw, true, ++tick);
            entered_bonus |= SceneTest_Top() == SCENE_BONUS;
            if (g_Session->stage_id == stage + 1 && M_InLife(GP_LIFE_ORB)) {
                break;
            }
        }
        CHECK(entered_bonus);
        CHECK_EQ_INT(g_Session->stage_id, stage + 1);
        CHECK(M_InLife(GP_LIFE_ORB));
        CHECK(g_StageObjects->cards == cards);
        CHECK(g_StageObjects->obstacles == obstacles);
        CHECK_EQ_INT(g_StageObjects->card_count, 1);
        CHECK(!g_Stage->cleared);
        CHECK_EQ_INT(m_Miss.phase, MISS_DONE);
    }
    Arena_Free(&f.arena);
}

TEST(miss_gameover_and_score_handoff_keep_prepared_storage)
{
    FIXTURE f;
    M_Init(&f);
    const STAGE_CARD *const cards = g_StageObjects->cards;

    f.arena.capacity = f.arena.used;
    const INPUT_SAMPLE raw = {};
    uint64_t tick = 0;
    m_Player.is_hit = true;
    bool entered_miss = false;
    for (int32_t i = 0; i < 1000; i++) {
        M_Tick(&raw, true, ++tick);
        entered_miss |= M_InLife(GP_LIFE_MISS);
        if (entered_miss && M_InLife(GP_LIFE_ORB)) {
            break;
        }
    }
    CHECK(entered_miss);
    CHECK_EQ_INT(g_Session->lives, 3);
    CHECK(m_Player.invincible);
    CHECK(!m_Player.is_hit);
    TestSession_Edit()->lives = 0;
    m_Player.is_hit = true;
    M_EnterLife(GP_LIFE_FRAME_BEGIN);
    for (int32_t i = 0; i < 200; i++) {
        M_Tick(&raw, true, ++tick);
        if (SceneTest_Top() == SCENE_SCORE_ENTRY) {
            break;
        }
    }
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SCORE_ENTRY);
    M_Tick(&raw, false, tick);
    CHECK(M_InGameOver(M_CONTINUE_DELAY));
    CHECK_EQ_INT(g_Session->continues_total, 1);
    CHECK_EQ_INT(g_Session->lives, 0);
    CHECK_EQ_INT(g_Session->resident_lives, 4);
    M_Tick(&(INPUT_SAMPLE) { .shot = true }, true, ++tick);
    CHECK(M_InGameOver(M_CONTINUE_DELAY));
    M_Tick(&(INPUT_SAMPLE) { .shot = true }, true, ++tick);
    CHECK(M_InLife(GP_LIFE_BLACK_OUT));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAMEPLAY);
    for (int32_t i = 0; i < 16; i++) {
        M_Tick(&raw, true, ++tick);
    }
    CHECK(M_InStage(GP_STAGE_TITLE));
    CHECK_EQ_INT(g_Session->stage_id, 0);
    CHECK(g_StageObjects->cards == cards);
    Arena_Free(&f.arena);
}

// Returns the tick on which the Continue prompt confirms Yes, with shot
// still held from the name entry for 8 ticks, released for 2, then
// pressed again.
static int32_t M_ContinueConfirmTick(const bool fix)
{
    FIXTURE f;
    M_Init(&f);

    TestSession_Edit()->settings.fix_debouncing = fix;
    SceneTest_Push(&m_Flow, SCENE_GAME_OVER);
    m_GameOver.phase = M_SCORING;
    SceneTest_Push(&m_Flow, SCENE_SCORE_ENTRY);
    uint64_t tick = 0;
    M_Tick(&(INPUT_SAMPLE) { .shot = true }, false, tick);
    int32_t confirmed = 0;
    for (int32_t i = 1; i <= 20 && confirmed == 0; i++) {
        const INPUT_SAMPLE raw = { .shot = i <= 8 || i > 10 };
        M_Tick(&raw, true, ++tick);
        if (M_InLife(GP_LIFE_BLACK_OUT)) {
            confirmed = i;
        }
    }
    CHECK_EQ_INT(m_GameOver.selection, 0);
    Arena_Free(&f.arena);
    return confirmed;
}

TEST(debouncing_fix_makes_continue_wait_for_a_fresh_press)
{
    CHECK_EQ_INT(M_ContinueConfirmTick(false), 1);
    CHECK_EQ_INT(M_ContinueConfirmTick(true), 12);
}

TEST(gameover_restores_defined_adjacent_array_values)
{
    const int16_t lefts[] = { 0, 80, 88 };
    const int16_t frames[] = { 12, 10, 11 };
    for (int32_t test = 0; test < 3; test++) {
        FIXTURE f;
        M_Init(&f);

        f.arena.capacity = f.arena.used;
        SceneTest_Push(&m_Flow, SCENE_GAME_OVER);
        memset(g_Video->pages[0], 9, VIDEO_PAGE_SIZE);
        memset(g_Video->pages[1], 3, VIDEO_PAGE_SIZE);
        const int16_t frame = frames[test];
        const int16_t left = lefts[test];
        m_GameOver.left[0] = m_GameOver.left[1] = left - frame * 8;
        m_GameOver.left[2] = left;
        m_GameOver.left[3] = m_GameOver.left[4] = left + frame * 8;
        for (int32_t i = 0; i < 5; i++) {
            m_GameOver.clipped[i] = m_GameOver.left[i] < 0;
            m_GameOver.top[i] = PLAYER_TOP;
        }
        m_GameOver.frame = frame;
        m_GameOver.phase = M_ANIMATION;
        Wait_BeginEdge(&m_GameOver.wait);
        M_Tick(&(INPUT_SAMPLE) {}, true, 1);
        CHECK_EQ_INT(
            g_Video->pages[0][PLAYER_TOP * VIDEO_WIDTH + left + frame * 8], 3);
        Arena_Free(&f.arena);
    }
}

TEST(gameover_redraws_orb_before_copying_the_miss_frame)
{
    FIXTURE f;
    M_Init(&f);

    f.arena.capacity = f.arena.used;
    memset(f.assets->stage.pixels + ORB_FIRST_IMAGE * 1024, 6, 1024);
    m_Player.is_hit = true;
    TestSession_Edit()->lives = 0;
    M_Tick(&(INPUT_SAMPLE) {}, false, 1);
    M_Tick(&(INPUT_SAMPLE) {}, true, 2);
    CHECK(M_InGameOver(M_ANIMATION));
    CHECK_EQ_INT(g_Video->pages[1][m_Orb.top * VIDEO_WIDTH + m_Orb.left], 6);
    Arena_Free(&f.arena);
}

TEST(real_gameover_score_registration_precedes_continue)
{
    for (uint8_t route = 0; route < 2; route++) {
        FIXTURE f;
        M_Init(&f);

        TestSession_Edit()->route = route;
        TestSession_Edit()->stage_id = 7;
        TestSession_Edit()->lives = 0;
        TestSession_Edit()->table_high_score = 3000;
        TestSession_Edit()->high_score = 4000;
        TestSession_Edit()->highest_score = 5000;
        Stage_BeginRun(2345, g_Stage->flip_cycle);
        m_Player.is_hit = true;
        uint64_t tick = 0;
        while (tick < 1000 && SceneTest_Top() != SCENE_SCORE_ENTRY) {
            M_Tick(&(INPUT_SAMPLE) {}, true, ++tick);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_SCORE_ENTRY);
        VFS *const user_files = Vfs_Create(&g_HeapAllocator);
        SCORE_SAVES loaded;
        CHECK(Result_Ignore(ScoreData_Load(nullptr, user_files, &loaded)));
        Vfs_Destroy(user_files);
        memset(&m_Saves, 0, sizeof(m_Saves));
        memcpy(m_Saves.tables, loaded.tables, sizeof(loaded.tables));
        SCORE_ASSETS assets = {
            .gameover = { .pixels = f.assets->backgrounds[0].pixels },
            .font = f.assets->menu_font,
        };
        const uint64_t edge = g_WaitVSync->edges;
        const int16_t count = g_WaitVSync->count1;
        const SCORE_ENTRY entry = {
            .score = (int32_t)g_Session->score,
            .stage = (int16_t)(g_Session->stage_id + 1),
            .route = "魔",
        };
        SCORE_ENTRY routed = entry;
        strcpy(routed.route, route == 0 ? "魔" : "地");
        const size_t used = f.arena.used;
        f.arena.capacity = used;
        Score_Begin(&assets, SCORE_GAMEOVER, 1, &routed);
        for (int32_t i = 0; i < 16; i++) {
            Music_Update();
            tick++;
            Wait_VSync();
            CHECK(!Score_Tick(&(INPUT_SAMPLE) {}));
        }
        CHECK_EQ_INT(g_WaitVSync->edges, edge + 16);
        CHECK_EQ_INT(g_WaitVSync->count1, count + 16);
        CHECK_EQ_INT(g_Session->continues_total, 0);
        tick++;
        Wait_VSync();
        CHECK(Score_Tick(&(INPUT_SAMPLE) { .ok = true }));
        CHECK(m_Saves.pending[1]);
        CHECK_EQ_INT(m_Saves.tables[1].entries[0].score, 2345);
        CHECK_EQ_INT(m_Saves.tables[1].entries[0].stage, 8);
        CHECK_EQ_STR(
            m_Saves.tables[1].entries[0].route, route == 0 ? "魔" : "地");
        Score_SyncSession();
        CHECK_EQ_INT(g_Session->table_high_score, 2345);
        M_Tick(&(INPUT_SAMPLE) {}, false, tick);
        CHECK(M_InGameOver(M_CONTINUE_DELAY));
        CHECK_EQ_INT(g_Session->continues_total, 1);
        CHECK_EQ_INT(g_Session->highest_score, 5000);
        CHECK_EQ_INT(g_WaitVSync->edges, edge + 17);
        M_Tick(&(INPUT_SAMPLE) { .shot = true }, true, ++tick);
        CHECK(M_InGameOver(M_CONTINUE_DELAY));
        M_Tick(&(INPUT_SAMPLE) { .shot = true }, true, ++tick);
        CHECK(M_InLife(GP_LIFE_BLACK_OUT));
        for (int32_t i = 0; i < 16; i++) {
            M_Tick(&(INPUT_SAMPLE) {}, true, ++tick);
        }
        CHECK(M_InStage(GP_STAGE_LABEL));
        CHECK_EQ_INT(g_Session->high_score, 2345);
        CHECK_EQ_INT(g_Session->highest_score, 5000);
        CHECK_EQ_INT(g_Session->stage_id, 7);
        CHECK_EQ_INT(g_Session->route, route);
        CHECK_EQ_INT(f.arena.used, used);
        Arena_Free(&f.arena);
    }
}

TEST(live_hud_high_score_is_distinct_from_run_history)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->table_high_score = 1000;
    TestSession_Edit()->high_score = 0xffffffff;
    TestSession_Edit()->highest_score = 42;
    GameManager_Reset();
    CHECK_EQ_INT(g_Session->high_score, 1000);
    CHECK_EQ_INT(g_Session->highest_score, 42);
    Stage_BeginRun(0x80000000, g_Stage->flip_cycle);
    Hud_ScoreAndCombo();
    CHECK_EQ_INT(g_Session->high_score, 0x80000000);
    CHECK_EQ_INT(g_Session->highest_score, 42);
    GameManager_Reset();
    CHECK_EQ_INT(g_Session->high_score, 1000);
    CHECK_EQ_INT(g_Session->highest_score, 42);
    Arena_Free(&f.arena);
}

TEST(ending_seed_is_saved_after_the_life_exit_scroll_wait)
{
    FIXTURE f;
    M_Init(&f);

    M_EnterLife(GP_LIFE_EXIT);
    TestSession_Edit()->lives = 0;
    TestSession_Edit()->frame_rand = 1234567;
    TestSession_Edit()->exit_rand = 99;
    Wait_BeginEdge(&g_GameManager.wait);
    M_Tick(&(INPUT_SAMPLE) {}, false, 1);
    CHECK_EQ_INT(g_Session->exit_rand, 99);
    CHECK(M_InLife(GP_LIFE_EXIT));
    M_Tick(&(INPUT_SAMPLE) {}, true, 2);
    CHECK_EQ_INT(g_Session->exit_rand, 1234567);
    CHECK(M_InGameOver(M_ANIMATION));
    CHECK_EQ_INT(g_Video->scroll_top, 0);
    Arena_Free(&f.arena);
}

TEST(disabled_gameplay_cannot_start_effects)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->settings.music = SETTINGS_MUSIC_OFF;
    Sound_Effect(SOUND_EFFECT_MISS);
    Music_Update();
    CHECK(!M_EffectSounds());
    TestSession_Edit()->settings.music = SETTINGS_MUSIC_FM;
    Sound_Effect(SOUND_EFFECT_MISS);
    CHECK(M_EffectSounds());
    Arena_Free(&f.arena);
}

TEST(disabled_gameplay_preserves_an_existing_opening_fade)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->settings.music = SETTINGS_MUSIC_OFF;
    MDRV *twin;
    CHECK(Result_Ignore(Mdrv_Init(
        f.assets->songs, GAMEPLAY_SONG_COUNT, &f.assets->effects, 8, 8,
        Arena_Allocator(&f.arena), &twin)));
    const size_t used = f.arena.used;
    Music_Play(15);
    Music_Fade();
    Mdrv_Play(twin, 15);
    Mdrv_Fade(twin, 1);
    for (int32_t i = 0; i < 10; i++) {
        Music_Update();
    }
    Mdrv_Render(twin, nullptr, 8000);
    Sound_Effect(SOUND_EFFECT_MISS);
    Sound_Load(3);
    Sound_Play();
    Sound_Stop();
    Sound_Fade();
    Sound_Stop();
    Sound_Stop();
    CHECK_EQ_INT(m_Song, 3);
    static MDRV_FRAME expected[4800];
    static MDRV_FRAME actual[4800];
    Mdrv_Render(twin, expected, 4800);
    Mdrv_Render(m_Driver, actual, 4800);
    CHECK(memcmp(expected, actual, sizeof(actual)) == 0);
    Music_Stop();
    CHECK_EQ_INT(f.arena.used, used);
    Arena_Free(&f.arena);
}

TEST(enabled_gameplay_controls_the_prepared_producer)
{
    FIXTURE f;
    M_Init(&f);
    Sound_Load(3);
    Sound_Play();
    Sound_Effect(SOUND_EFFECT_MISS);
    CHECK(M_EffectSounds());
    Sound_Effect(SOUND_EFFECT_MISS);
    Sound_Fade();
    Sound_Load(4);
    Sound_Play();
    CHECK_EQ_INT(m_Song, 4);
    CHECK(!M_EffectSounds());
    Sound_Effect(SOUND_EFFECT_MISS);
    Sound_Stop();
    CHECK(!M_EffectSounds());
    Sound_Load(5);
    Sound_Play();
    Sound_Effect(SOUND_EFFECT_MISS);
    Sound_Stop();
    CHECK(!M_EffectSounds());
    Arena_Free(&f.arena);
}

TEST(prepared_output_survives_world_reset_and_opening_controls)
{
    CHECK(Result_Ignore(Audio_Init()));
    FIXTURE f;
    M_Init(&f);
    GAME_AUDIO *output;
    CHECK(Result_Ignore(GameAudio_Prepare(Arena_Allocator(&f.arena), &output)));
    Music_BindOutput(output);
    Sound_Effect(SOUND_EFFECT_MISS);
    Music_Update();
    const size_t used = f.arena.used;
    GameManager_Reset();
    CHECK(m_Output == output);
    Music_Fade();
    Music_Update();
    float samples[3200];
    const Uint64 deadline = SDL_GetTicks() + 5000;
    bool mixed = AudioBackend_Mix(samples, 1600);
    while (!mixed && SDL_GetTicks() < deadline) {
        SDL_Delay(1);
        mixed = AudioBackend_Mix(samples, 1600);
    }
    CHECK(mixed);
    bool nonzero = false;
    for (size_t i = 0; i < 3200; i++) {
        nonzero |= samples[i] != 0;
    }
    CHECK(nonzero);
    CHECK_EQ_INT(f.arena.used, used);
    Music_BindOutput(nullptr);
    GameAudio_Free(output);
    Audio_Shutdown();
    Arena_Free(&f.arena);
}

TEST(reset_restores_prepared_defaults_without_rebuilding_storage)
{
    CHECK(Result_Ignore(Audio_Init()));
    FIXTURE f;
    M_Init(&f);

    GAME_AUDIO *output;
    CHECK(Result_Ignore(GameAudio_Prepare(Arena_Allocator(&f.arena), &output)));
    Music_BindOutput(output);
    Sound_Load(4);
    Sound_Play();
    Music_Update();
    const void *const numbers = m_Hud.numbers;
    const void *const backgrounds = m_Health.backgrounds;
    const size_t used = f.arena.used;
    BossStrategy_Get(BOSS_SINGYOKU)
        ->setup(f.assets->bosses[BOSS_SINGYOKU], &(BOSS_CONTEXT) {});
    CHECK((*g_Boss) != nullptr);
    memset(&g_GameManager, 0xa5, sizeof(g_GameManager));
    m_Stage.frame = UINT32_MAX;
    Stage_Enter(BOSS_SINGYOKU);
    GameManager_Reset();
    CHECK_EQ_INT(f.arena.used, used);
    CHECK(m_Group.active == &f.assets->groups[Session_GetStageGroup()]);
    CHECK(M_InStage(GP_STAGE_BEGIN));
    CHECK(g_Stage->first_stage && g_GameManager.wait_for_shot);
    CHECK_EQ_INT(g_Stage->frame, 0);
    CHECK((*g_Boss) == nullptr);
    CHECK_EQ_INT(g_Stage->boss, BOSS_NONE);
    CHECK_EQ_INT(g_WaitVSync->edges, 0);
    CHECK_EQ_INT(m_Player.left, 304);
    CHECK_EQ_INT(m_Hud.score_previous, 0);
    CHECK(m_Hud.numbers == numbers);
    CHECK(m_Health.backgrounds == backgrounds);
    CHECK(g_Tram->visible);
    CHECK_EQ_INT(g_Tram->pixels[VIDEO_PAGE_SIZE - 1], 0);
    Music_BindOutput(nullptr);
    GameAudio_Free(output);
    Audio_Shutdown();
    Arena_Free(&f.arena);
}
