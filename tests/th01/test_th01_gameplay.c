#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th01/fakes/program.h"
#include "tests/th01/fakes/tick.h"
#include "tests/th01/th01_assets.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/audio.h"
#include "th01/bonus.h"
#include "th01/orb.h"
#include "th01/player.h"
#include "th01/scene.h"
#include "th01/scenes/bonus.h"
#include "th01/scenes/game_over.h"
#include "th01/scenes/gameplay.h"
#include "th01/scenes/pause.h"
#include "th01/session.h"
#include "th01/stage.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

typedef struct {
    ARENA arena;
    GAMEPLAY_ASSETS *assets;
    BONUS_STAGE_ASSETS bonus;
    uint64_t tick;
} FIXTURE;

static RESULT M_BeginNothing(const SCENE from)
{
    return OK;
}

// Score registration finishes in its first tick.
static void M_UpdateScoreEntry(void)
{
    Scene_Notify(SCENE_EVENT_DONE);
}

static const SCENE_STRATEGY m_ScoreEntry = {
    .begin = M_BeginNothing,
    .update = M_UpdateScoreEntry,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = &g_SceneGameplay, [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_BONUS] = &g_SceneBonus,       [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_SCORE_ENTRY] = &m_ScoreEntry,
};

static const SCENE_EDGE m_GameplayEdges[] = {
    { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
    { .on = SCENE_EVENT_STAGE_CLEAR, .push = SCENE_BONUS },
    { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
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

// Runs the scenes for one host tick, with a reference VSync in it.
static void M_Tick(FIXTURE *const f, const INPUT_SAMPLE raw)
{
    fake_Tick.raw = &raw;
    fake_Tick.reference_edge = true;
    fake_Tick.host_tick = ++f->tick;
    Wait_VSync();
    SceneStrategy_Update(true);
    Scene_Apply();
    fake_Tick.raw = nullptr;
}

// Runs ticks without input until top is on top, at most count of them,
// and returns whether it is.
static bool M_RunUntilTop(FIXTURE *const f, const SCENE top, int32_t count)
{
    while (count-- > 0 && SceneTest_Top() != top) {
        M_Tick(f, (INPUT_SAMPLE) {});
    }
    return SceneTest_Top() == top;
}

// Begins gameplay at the first stage and runs it until its frames run.
static void M_Init(FIXTURE *const f)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    Arena_Init(&f->arena, "gameplay", 64 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&f->arena);
    Video_Init(a);
    Session_Init();
    SESSION *const session = TestSession_Edit();
    session->lives = 4;
    session->bombs = 1;
    session->settings.difficulty = 1;
    session->settings.bombs = 1;
    session->settings.lives_extra = 2;
    session->settings.music = SETTINGS_MUSIC_FM;
    fake_Assets.gameplay = *Th01TestAssets_Create(a);
    f->assets = &fake_Assets.gameplay;
    f->assets->bonus = &f->bonus;
    CHECK(Result_Log(
        Audio_InitDriver(
            a, f->assets->music.songs, MUSIC_SONG_COUNT, &f->assets->effects),
        LOG_LEVEL_ERROR));
    Wait_BeginApplication();
    Gameplay_Init(a, f->assets);
    Gameplay_Reset();
    const INPUT_SAMPLE raw = {};
    fake_Tick.raw = &raw;
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    fake_Tick.raw = nullptr;
    for (int32_t i = 0; i < 2000 && g_Stage->frame == 0; i++) {
        M_Tick(f, (INPUT_SAMPLE) { .shot = (i & 1) != 0 });
    }
    CHECK(g_Stage->frame != 0);
}

TEST(a_shot_starts_the_stage_and_frames_allocate_nothing)
{
    FIXTURE f;
    M_Init(&f);
    const size_t used = f.arena.used;
    const uint32_t frame = g_Stage->frame;
    for (int32_t i = 0; i < 100; i++) {
        M_Tick(&f, (INPUT_SAMPLE) {});
    }
    CHECK(g_Stage->frame > frame);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(f.arena.used, used);
    Arena_Free(&f.arena);
}

TEST(a_hit_costs_a_life_and_the_stage_goes_on)
{
    FIXTURE f;
    M_Init(&f);
    Player_EndInvincibility();
    Player_Hit();
    for (int32_t i = 0; i < 1000 && g_Session->lives == 4; i++) {
        M_Tick(&f, (INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(g_Session->lives, 3);
    for (int32_t i = 0; i < 1000 && g_Player->is_hit; i++) {
        M_Tick(&f, (INPUT_SAMPLE) { .shot = (i & 1) != 0 });
    }
    CHECK(!g_Player->is_hit);
    CHECK(g_Player->invincible);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_GAMEPLAY);
    Arena_Free(&f.arena);
}

TEST(a_cleared_stage_opens_the_bonus)
{
    FIXTURE f;
    M_Init(&f);
    Stage_Clear();
    CHECK(M_RunUntilTop(&f, SCENE_BONUS, 1000));
    CHECK_EQ_INT(g_Session->stage_id, 1);
    CHECK_EQ_INT(g_Session->lives, 4);
    Arena_Free(&f.arena);
}

TEST(the_last_life_lost_opens_game_over_then_the_score_entry)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->lives = 0;
    Player_EndInvincibility();
    Player_Hit();
    CHECK(M_RunUntilTop(&f, SCENE_SCORE_ENTRY, 1000));
    CHECK_EQ_INT(g_Session->lives, 0);
    CHECK_EQ_INT(g_Session->continues_total, 0);
    Arena_Free(&f.arena);
}

// Returns the tick after the score entry on which the run continues with
// its lives back, with shot held for 8 ticks, released for 2, then pressed
// again.
static int32_t M_ContinueConfirmTick(const bool fix)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->settings.fix_debouncing = fix;
    TestSession_Edit()->lives = 0;
    Player_EndInvincibility();
    Player_Hit();
    CHECK(M_RunUntilTop(&f, SCENE_SCORE_ENTRY, 1000));
    M_Tick(&f, (INPUT_SAMPLE) { .shot = true });
    int32_t confirmed = 0;
    for (int32_t i = 1; i <= 40 && confirmed == 0; i++) {
        M_Tick(&f, (INPUT_SAMPLE) { .shot = i <= 8 || i > 10 });
        if (g_Session->lives > 0) {
            confirmed = i;
        }
    }
    CHECK_EQ_INT(g_Session->continues_total, 1);
    Arena_Free(&f.arena);
    return confirmed;
}

TEST(debouncing_fix_makes_continue_wait_for_a_fresh_press)
{
    CHECK_EQ_INT(M_ContinueConfirmTick(false), 16);
    CHECK_EQ_INT(M_ContinueConfirmTick(true), 28);
}
