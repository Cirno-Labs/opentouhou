#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/text.h"
#include "th01/display/video.h"
#include "th01/hud.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/stage_timer.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/random.h"

typedef struct {
    ARENA arena;
    GRF mask;
    PTN sprites;
    FONTS_TEXT font;
} FIXTURE;

static void M_Init(FIXTURE *const f)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    Random_Seed(1);
    Wait_BeginApplication();
    StageTimer_Init();
    Arena_Create(&f->arena, "timer", 2 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&f->arena);
    Video_Init(a);
    Hud_Init(a);
    Text_InitRam();
    TEXT_GLYPH glyphs[105] = {};
    for (int32_t i = 0; i < 105; i++) {
        glyphs[i].code_point = (uint32_t)(i < 95 ? i + 32 : i - 95 + 0xff10);
        glyphs[i].width = i < 95 ? 8 : 16;
        for (int32_t y = 0; y < 16; y++) {
            glyphs[i].rows[y] = i == 0 ? 0 : 0x8000;
        }
    }
    CHECK(Result_Ignore(FontAssets_LoadGlyphs(glyphs, 105, a, &f->font)));
    f->mask.coverage = Allocator_AllocZ(a, 640 * 66);
    f->sprites = (PTN) { .count = 1, .pixels = Allocator_AllocZ(a, 1024) };
    Hud_Load(&f->mask, &f->sprites, &f->font);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_NORMAL;
    TestSession_Edit()->stage_id = 0;
    Hud_Redraw(true, 0, 1000, 0, 0);
}

// Starts stage 0 (1000 frames) and ticks the timer down to time.
static void M_RunTo(const uint16_t time)
{
    TestSession_Edit()->stage_id = 0;
    StageTimer_Redraw(false, false, 0, 0, 0, 0);
    while (g_StageTimer->time > time) {
        CHECK(StageTimer_TickAndPut());
    }
}

// Runs the timer out and through its HARRY UP wait.
static void M_Hurry(void)
{
    M_RunTo(2);
    for (int32_t i = 0; i < 2 * 27 + 1; i++) {
        if (StageTimer_TickAndPut()) {
            break;
        }
        Wait_VSync();
    }
    CHECK_EQ_INT(g_StageTimer->phase, STAGE_TIMER_IDLE);
    CHECK_EQ_INT(g_StageTimer->time, 0);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 0);
}

// Ticks the timer count times; past zero each tick rains.
static void M_Tick(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK(StageTimer_TickAndPut());
    }
}

TEST(route_table_and_reinitialization_keep_cycle)
{
    FIXTURE f;
    M_Init(&f);
    M_Hurry();
    M_Tick(255);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 255);
    CHECK_EQ_INT(g_StageTimer->frames_since_hurry, 255);
    const uint16_t expected[2][20] = {
        {
            1000, 1000, 1000, 1000, 2000, 1200, 1200, 1200, 1200, 3000,
            1400, 1400, 1400, 1400, 4000, 1600, 1600, 1600, 600,  6000,
        },
        {
            1000, 1000, 1000, 1000, 2000, 1200, 1200, 1200, 1200, 2000,
            1400, 1400, 1400, 1400, 4000, 1600, 1800, 1800, 1600, 8000,
        },
    };
    for (int16_t route = 0; route < 2; route++) {
        for (int16_t stage = 0; stage < 20; stage++) {
            TestSession_Edit()->stage_id = stage;
            StageTimer_Redraw(false, false, route, 0, 0, 0);
            CHECK_EQ_INT(g_StageTimer->time, expected[route][stage]);
            CHECK_EQ_INT(g_StageTimer->hurry_cycle, 255);
            CHECK_EQ_INT(g_StageTimer->frames_since_hurry, 0);
        }
    }
    Arena_Free(&f.arena);
}

TEST(transition_waits_suspend_without_replaying_side_effects)
{
    FIXTURE f;
    M_Init(&f);
    M_RunTo(2);
    CHECK(!StageTimer_TickAndPut());
    CHECK_EQ_INT(g_StageTimer->phase, STAGE_TIMER_WAIT_HURRY);
    CHECK_EQ_INT(g_Text->pixels[80 * 640], 3);
    for (int32_t i = 0; i < 26; i++) {
        Wait_VSync();
        CHECK(!StageTimer_TickAndPut());
    }
    Wait_VSync();
    CHECK(!StageTimer_TickAndPut());
    CHECK_EQ_INT(g_StageTimer->phase, STAGE_TIMER_WAIT_UP);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_Text->pixels[80 * 640], 1);
    CHECK_EQ_INT(g_Text->pixels[80 * 640 + 192], 3);
    for (int32_t i = 0; i < 27; i++) {
        Wait_VSync();
    }
    CHECK(StageTimer_TickAndPut());
    CHECK_EQ_INT(g_PelletPool->speed, 2);
    CHECK_EQ_INT(g_StageTimer->frames_since_hurry, 0);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 0);
    CHECK_EQ_INT(g_Text->pixels[80 * 640 + 192], 0);
    Arena_Free(&f.arena);
}

TEST(ready_count_is_consumed_before_first_suspension_and_extension_wraps)
{
    FIXTURE f;
    M_Init(&f);
    M_RunTo(2);
    for (int32_t i = 0; i < 31; i++) {
        Wait_VSync();
    }
    CHECK(!StageTimer_TickAndPut());
    CHECK_EQ_INT(g_StageTimer->phase, STAGE_TIMER_WAIT_UP);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    for (int32_t i = 0; i < 27; i++) {
        Wait_VSync();
    }
    CHECK(StageTimer_TickAndPut());
    M_Tick(81);
    StageTimer_ExtendAndPut();
    CHECK_EQ_INT(g_StageTimer->time, 1000);
    CHECK_EQ_INT(g_StageTimer->frames_since_hurry, 0);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 81);
    // 1000 + 322 * 200 - 2 * 50 + 200 = 65500.
    for (int32_t i = 0; i < 322; i++) {
        StageTimer_ExtendAndPut();
    }
    M_Tick(50);
    StageTimer_ExtendAndPut();
    CHECK_EQ_INT(g_StageTimer->time, 65500);
    StageTimer_ExtendAndPut();
    CHECK_EQ_INT(g_StageTimer->time, 164);
    Arena_Free(&f.arena);
}

TEST(full_pool_consumes_x_only_and_cycle_and_frame_wrap)
{
    FIXTURE f;
    M_Init(&f);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_LUNATIC;
    M_Hurry();
    // The rain fills the pool long before both counters wrap.
    M_Tick(65535);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 255);
    CHECK_EQ_INT(g_StageTimer->frames_since_hurry, 65535);
    for (int32_t i = 0; i < PELLETS_COUNT; i++) {
        CHECK(g_PelletPool->slots[i].moving);
    }
    RANDOM_STATE expected = { .seed = g_Random->seed };
    for (int32_t i = 0; i < 4; i++) {
        RandomState_U15(&expected);
    }
    CHECK(StageTimer_TickAndPut());
    CHECK_EQ_INT(g_StageTimer->frames_since_hurry, 0);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 0);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK(StageTimer_TickAndPut());
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    while (g_StageTimer->frames_since_hurry < 499) {
        CHECK(StageTimer_TickAndPut());
    }
    expected.seed = g_Random->seed;
    for (int32_t i = 0; i < 4; i++) {
        RandomState_U15(&expected);
    }
    CHECK(StageTimer_TickAndPut());
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    Arena_Free(&f.arena);
}

TEST(redraw_does_not_claim_world_timer_initialization)
{
    FIXTURE f;
    M_Init(&f);
    M_Hurry();
    M_Tick(97);
    TestSession_Edit()->stage_id = 19;
    StageTimer_Redraw(true, false, 1, 0, 0, 0);
    CHECK_EQ_INT(g_StageTimer->time, 8000);
    CHECK_EQ_INT(g_StageTimer->hurry_cycle, 97);
    while (g_StageTimer->time > 750) {
        CHECK(StageTimer_TickAndPut());
    }
    StageTimer_Redraw(false, true, 0, 0, 0, 0);
    CHECK_EQ_INT(g_StageTimer->time, 750);
    StageTimer_Redraw(false, false, 0, 0, 0, 0);
    CHECK_EQ_INT(g_StageTimer->time, 6000);
    Arena_Free(&f.arena);
}
