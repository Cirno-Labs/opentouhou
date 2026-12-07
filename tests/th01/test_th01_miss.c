#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_wait.h"
#include "tests/th01/th01_world.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/miss.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/stage_timer.h"

#include "core/base/arena.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PTN miko;
    PTN stage;
    DRAW_TEXT_FONT font;
} CASE;

static void M_Init(CASE *const state, const int16_t left, const int16_t bombs)
{
    *state = (CASE) {};
    Th01Test_ResetWorld();
    Player_MoveTo(left);
    Player_SetBombs(bombs);
    Player_Hit();
    Player_BecomeInvincible();
    Player_GrantInvincibility(71);
    Player_SetBombFrame(941);
    Orb_Teleport(100, 100);
    Orb_SetVelocityX(ORB_X_LEFT_4);
    for (int32_t i = 0; i < 8; i++) {
        Orb_AdvanceMotion();
    }
    Orb_Teleport(100, 100);
    Orb_SetVelocityX(ORB_X_STILL);
    Random_Seed(1);
    Input_Clear();
    const INPUT_SAMPLE both = { .shot = true, .strike = true };
    Input_SenseGame(&both, false);
    Input_SenseGame(&(INPUT_SAMPLE) {}, false);
    Input_SenseGame(&both, false);
    Arena_Create(&state->arena, "miss", 1024 * 1024);
    Video_Init(Arena_Allocator(&state->arena));
    memset(g_Video->pages[0], 6, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 2, VIDEO_PAGE_SIZE);
    state->miko =
        (PTN) { .count = 24, .pixels = Arena_Alloc(&state->arena, 24 * 1024) };
    state->stage =
        (PTN) { .count = 7, .pixels = Arena_Alloc(&state->arena, 7 * 1024) };
    for (int32_t i = 0; i < 24; i++) {
        memset(state->miko.pixels + i * 1024, i % 14 + 1, 1024);
    }
    memset(state->stage.pixels, 4, 7 * 1024);
    ShotPool_Add(120, 200);
    Hud_Init(Arena_Allocator(&state->arena));
    Hud_Load(nullptr, &state->stage, &state->font);
    StageTimer_Init();
}

TEST(miss_keeps_initial_artifacts_and_uses_one_random_draw)
{
    CASE state;
    M_Init(&state, 304, 1);
    Miss_Init();
    Wait_BeginApplication();
    TestSession_Edit()->settings.difficulty = DIFFICULTY_NORMAL;
    TestSession_Edit()->lives = 2;
    CHECK(IS_OK(Miss_ValidateSprites(&state.miko, &state.stage)));
    RANDOM_STATE rng = { .seed = g_Random->seed };
    const int32_t expected_image = RandomState_U15(&rng) % 8 == 0 ? 23 : 22;
    Miss_Begin(&state.miko, &state.stage);
    CHECK_EQ_INT(g_Random->seed, rng.seed);
    CHECK_EQ_INT(Th01Test_Pixel(0, 304, 352), 6);
    CHECK_EQ_INT(Th01Test_Pixel(0, 304, 368), expected_image % 14 + 1);
    CHECK_EQ_INT(Th01Test_Pixel(0, 100, 100), 4);
    CHECK(!Miss_Resume(&state.miko, &state.stage, 1));
    CHECK_EQ_INT(g_StageTimer->time, 0);
    Wait_VSync();
    CHECK(!Miss_Resume(&state.miko, &state.stage, 1));
    CHECK_EQ_INT(g_Video->scroll_top, 0);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    Wait_VSync();
    CHECK(!Miss_Resume(&state.miko, &state.stage, 1));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    Wait_VSync();
    CHECK(!Miss_Resume(&state.miko, &state.stage, 1));
    CHECK_EQ_INT(g_Video->scroll_top, 392);
    Arena_Free(&state.arena);
}

TEST(full_miss_preserves_drift_state_timing_and_hud_cap_order)
{
    const int16_t starts[] = { 0, 1, 159, 304, 305, 448, 607, 608 };
    const int16_t counts[] = { 0, 7, -1 };
    for (int32_t x = 0; x < 8; x++) {
        for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
            for (int32_t variant = 0; variant < 3; variant++) {
                CASE state;
                M_Init(&state, starts[x], variant == 0 ? 1 : 4);
                const int16_t extra_bombs = variant == 0 //
                    ? 1
                    : variant == 1 //
                        ? 1
                        : 2;
                TestSession_Edit()->settings.difficulty = difficulty;
                TestSession_Edit()->lives = variant;
                const ORB orb = *g_Orb;
                const size_t used = state.arena.used;
                Wait_BeginApplication();
                Th01Test_SetVSync((uint16_t)counts[variant], 32760);
                Miss_Init();
                Miss_Begin(&state.miko, &state.stage);
                const uint32_t rng = g_Random->seed;
                int32_t edges = 0;
                while (!Miss_Resume(&state.miko, &state.stage, extra_bombs)
                       && edges < 100) {
                    const PLAYER player = *g_Player;
                    const int16_t scroll = g_Video->scroll_top;
                    const VSYNC_COUNTERS timing = *g_WaitVSync;
                    CHECK(!Miss_Resume(&state.miko, &state.stage, extra_bombs));
                    CHECK(memcmp(g_Player, &player, sizeof(PLAYER)) == 0);
                    CHECK_EQ_INT(g_Video->scroll_top, scroll);
                    CHECK(memcmp(g_WaitVSync, &timing, sizeof(timing)) == 0);
                    Wait_VSync();
                    edges++;
                }
                CHECK_EQ_INT(edges, variant == 0 ? 82 : variant == 1 ? 81 : 83);
                CHECK_EQ_INT(g_Random->seed, rng);
                CHECK_EQ_INT(state.arena.used, used);
                CHECK(memcmp(g_Orb, &orb, sizeof(ORB)) == 0);
                const int16_t right =
                    starts[x] + 160 >= 608 ? 608 : starts[x] + 160;
                CHECK_EQ_INT(g_Player->left, right + 20 * ((304 - right) / 20));
                CHECK(g_Player->is_hit);
                CHECK(g_Player->invincible);
                CHECK_EQ_INT(g_Player->invincibility_time, 71);
                CHECK_EQ_INT(g_Player->bomb_frame, 941);
                CHECK(!g_Input->bomb);
                CHECK(g_Input->shot);
                CHECK(g_Input->strike);
                const int8_t deflection[] = { 15, 12, 10, 8 };
                CHECK_EQ_INT(
                    g_Player->deflect_duration, deflection[difficulty]);
                CHECK_EQ_INT(g_Video->scroll_top, 0);
                CHECK_EQ_INT(g_Player->remaining_bombs, variant == 0 ? 2 : 5);
                CHECK_EQ_INT(g_StageTimer->time, 1000);
                CHECK_EQ_INT(g_PelletPool->speed, -2);
                CHECK_EQ_INT(g_WaitVSync->count1, 0);
                CHECK(Miss_Resume(&state.miko, &state.stage, extra_bombs));
                Arena_Free(&state.arena);
            }
        }
    }
}
