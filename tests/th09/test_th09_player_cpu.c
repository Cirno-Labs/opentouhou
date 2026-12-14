#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "tests/th09/th09_ecl_builder.h"
#include "tests/th09/th09_ecl_setup.h"
#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/enemy.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/memory.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/random.h"

#define M_MOVE_MASK                                                            \
    (BUTTONS_MASK_up | BUTTONS_MASK_down | BUTTONS_MASK_left                   \
     | BUTTONS_MASK_right)

static char *m_Directory;
static int32_t m_Frames; // since P1 entered

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
        m_Frames++;
    }
}

// Registers both sides as Reimu played by the CPU, at the session's CPU
// levels, and brings P1 in until it is alive at 0, 384.
static void M_Setup(const char *const case_name, const bool match)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Gui_FreeMsg(); // no dialogue runs
    if (match) {
        Session_SetMode(SESSION_MODE_MATCH);
        Session_SetDifficulty(DIFFICULTY_EASY);
        Session_SetStageChoice(CHARACTER_REIMU);
        Session_PickOpponent();
    }
    Random_Seed(1234);
    m_Directory = TestDir_Prepare(case_name);
    Th09Data_WriteSht(m_Directory, "pl00.sht");
    M_WriteAnm("pl00.anm");
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
        Session_SetLives(side, 3);
        CHECK(Result_Log(Player_Register(side, &g_PlayerCpu), LOG_LEVEL_ERROR));
    }
    Player_Enter(SIDE_P1);
    m_Frames = 0;
    const PLAYER *const player = &g_Players[SIDE_P1];
    for (int32_t i = 0; i < 200 && player->state.value != PLAYER_ALIVE; i++) {
        M_Run(1);
    }
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    CHECK(player->pos.x == 0.0f && player->pos.y == 384.0f);
}

static void M_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Player_Remove(side);
    }
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Puts a threat dist below P1 for the next frame.
static void M_ThreatBelow(const float dist, const float size)
{
    const VEC3 below = { 0.0f, dist, 0.0f };
    const VEC3 at = Vec3_Add(g_Players[SIDE_P1].pos, below);
    Player_AddThreat(SIDE_P1, at, (VEC3) { size, size, 0.0f }, nullptr);
}

TEST(a_clear_field_keeps_the_cpu_still_and_draws_nothing)
{
    M_Setup("still", false);
    const int32_t generated = g_Random->generated;
    M_Run(20);
    const PLAYER *const player = &g_Players[SIDE_P1];
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, 0);
    CHECK(player->pos.x == 0.0f && player->pos.y == 384.0f);
    CHECK_EQ_INT(g_Random->generated, generated);
    M_Teardown();
}

// At 0, 384 the region's order tries standing still, then up. Up is clear
// of a threat 30 below with the widest box, and six equal steps make the
// CPU draw a sidestep of up: left or right.
TEST(a_threat_moves_the_cpu_by_its_region_and_draws_one_sidestep)
{
    M_Setup("sidestep", false);
    RANDOM_STATE expected = *g_Random;
    const uint16_t pick = RandomState_U16InRange(&expected, 2);
    M_ThreatBelow(30.0f, 4.0f);
    M_Run(1);
    const PLAYER *const player = &g_Players[SIDE_P1];
    const uint16_t sidestep =
        pick == 0 ? BUTTONS_MASK_left : BUTTONS_MASK_right;
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, sidestep);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    // The sidestep runs on without drawing again.
    M_Run(3);
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, sidestep);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    M_Teardown();
}

// A threat on the player leaves no spot clear: the CPU bombs while its
// guard lasts, which level 0 never gives.
TEST(a_trapped_cpu_bombs_only_while_its_level_guards)
{
    M_Setup("trapped", false);
    M_ThreatBelow(0.0f, 200.0f);
    M_Run(1);
    const PLAYER *const player = &g_Players[SIDE_P1];
    CHECK_EQ_INT(player->input.pressed & BUTTONS_MASK_bomb, 0);
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, 0);
    CHECK_EQ_INT(player->state.value, PLAYER_DYING);
    M_Teardown();

    M_Setup("guarded", true);
    M_ThreatBelow(0.0f, 200.0f);
    M_Run(1);
    CHECK_EQ_INT(player->input.pressed & BUTTONS_MASK_bomb, BUTTONS_MASK_bomb);
    CHECK_EQ_INT(player->input.held & BUTTONS_MASK_bomb, BUTTONS_MASK_bomb);
    M_Teardown();
}

// Easy matches play level 10: a guard of 10 seconds on the last life, the
// countdown, and rank 2.
TEST(the_level_sets_the_countdown_and_the_rank)
{
    M_Setup("level", true);
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P1], 10);
    CHECK_EQ_INT(Player_GetCpuCountdown(SIDE_P1), 600 - m_Frames);
    M_Run(5);
    CHECK_EQ_INT(Player_GetCpuCountdown(SIDE_P1), 600 - m_Frames);
    CHECK_EQ_INT(g_Session->rank.cpu, 2);
    M_Teardown();
}

// Plays the first sidestep of a fresh CPU and its 8 frames, then stands
// still, so that the steps differ and the next moves draw nothing.
static void M_Prime(void)
{
    M_ThreatBelow(30.0f, 4.0f);
    M_Run(1 + 8);
    M_Run(2);
    CHECK_EQ_INT(g_Players[SIDE_P1].input.held & M_MOVE_MASK, 0);
}

// With every spot inside the widest box's reach, the second box finds up
// clear; with every spot inside the second's too, the hitbox does, which
// no longer tries standing still.
TEST(smaller_boxes_take_over_when_the_wider_ones_touch)
{
    M_Setup("tiers", false);
    M_Prime();
    const int32_t generated = g_Random->generated;
    const PLAYER *const player = &g_Players[SIDE_P1];
    M_ThreatBelow(11.0f, 2.0f);
    M_Run(1);
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, BUTTONS_MASK_up);
    M_ThreatBelow(5.0f, 2.0f);
    M_Run(1);
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, BUTTONS_MASK_up);
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    CHECK_EQ_INT(g_Random->generated, generated);
    M_Teardown();
}

// Six moves up in a row make the seventh draw a sidestep.
TEST(six_equal_moves_draw_a_sidestep)
{
    M_Setup("six", false);
    M_Prime();
    const int32_t generated = g_Random->generated;
    const PLAYER *const player = &g_Players[SIDE_P1];
    for (int32_t i = 0; i < 6; i++) {
        M_ThreatBelow(30.0f, 4.0f);
        M_Run(1);
        CHECK_EQ_INT(player->input.held & M_MOVE_MASK, BUTTONS_MASK_up);
    }
    CHECK_EQ_INT(g_Random->generated, generated);
    RANDOM_STATE expected = *g_Random;
    const uint16_t pick = RandomState_U16InRange(&expected, 2);
    M_ThreatBelow(30.0f, 4.0f);
    M_Run(1);
    const uint16_t sidestep =
        pick == 0 ? BUTTONS_MASK_left : BUTTONS_MASK_right;
    CHECK_EQ_INT(player->input.held & M_MOVE_MASK, sidestep);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    M_Teardown();
}

// Runs a frame with a drop at x, y and returns P1's move buttons.
static uint16_t M_HeadForDrop(const float x, const float y)
{
    M_Setup("drop", false);
    Player_AddDrop(SIDE_P1, 2, (VEC3) { x, y, 0.0f });
    M_Run(1);
    const uint16_t held = g_Players[SIDE_P1].input.held & M_MOVE_MASK;
    M_Teardown();
    return held;
}

// With nothing to dodge, the CPU heads diagonally for the drop: up while
// the drop's mark, halfway to y 400, is above it.
TEST(the_cpu_heads_for_a_drop)
{
    const uint16_t up = BUTTONS_MASK_up;
    const uint16_t down = BUTTONS_MASK_down;
    const uint16_t left = BUTTONS_MASK_left;
    const uint16_t right = BUTTONS_MASK_right;
    CHECK_EQ_INT(M_HeadForDrop(100.0f, 100.0f), up | right);
    CHECK_EQ_INT(M_HeadForDrop(-100.0f, 100.0f), up | left);
    CHECK_EQ_INT(M_HeadForDrop(100.0f, 450.0f), down | right);
    CHECK_EQ_INT(M_HeadForDrop(2.0f, 100.0f), 0);
}

// Runs a frame with an enemy at x, y, and a drop at drop_x, 100 unless
// drop_x is -1000, and returns P1's move buttons.
static uint16_t M_HeadForEnemy(const float x, const float y, const float drop_x)
{
    EclSetup_Prepare("enemy");
    const int32_t sub = EclBuilder_BeginSub(&g_EclSetupEnemy);
    ECL_INSTR(&g_EclSetupEnemy, sub, 0, ECL_OP_WAIT, 0, 1000);
    EclSetup_Register();
    Player_Remove(SIDE_P1);
    CHECK(Result_Log(Player_Register(SIDE_P1, &g_PlayerCpu), LOG_LEVEL_ERROR));
    Player_Enter(SIDE_P1);
    const PLAYER *const player = &g_Players[SIDE_P1];
    for (int32_t i = 0; i < 200 && player->state.value != PLAYER_ALIVE; i++) {
        M_Run(1);
    }
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    const VEC3 pos = { x, y, 0.0f };
    CHECK(EclSetup_Spawn(ECL_FILE_ENEMY, sub, pos, false)->flags.active);
    if (drop_x > -999.0f) {
        Player_AddDrop(SIDE_P1, 2, (VEC3) { drop_x, 100.0f, 0.0f });
    }
    M_Run(1);
    const uint16_t held = player->input.held & M_MOVE_MASK;
    // The pool outlives its elements: an update without enemies clears its
    // target and first for the tests after, which register no pools.
    EnemyPool_Reset(SIDE_P1);
    M_Run(1);
    EclSetup_Teardown();
    return held;
}

// With no drop, the CPU heads for 128 below the first enemy; a drop goes
// first.
TEST(the_cpu_heads_below_an_enemy)
{
    const uint16_t up = BUTTONS_MASK_up;
    const uint16_t down = BUTTONS_MASK_down;
    const uint16_t left = BUTTONS_MASK_left;
    const uint16_t right = BUTTONS_MASK_right;
    CHECK_EQ_INT(M_HeadForEnemy(100.0f, 100.0f, -1000.0f), up | right);
    CHECK_EQ_INT(M_HeadForEnemy(-100.0f, 300.0f, -1000.0f), down | left);
    CHECK_EQ_INT(M_HeadForEnemy(100.0f, 100.0f, -100.0f), up | left);
}

// With the gauge full, the CPU holds shoot to charge, then lets go once
// the charge reaches the release gauge and draws the next one.
TEST(the_cpu_releases_its_charge_at_the_rolled_gauge)
{
    M_Setup("release", false);
    Player_AddGauge(SIDE_P1, PLAYER_GAUGE_MAX);
    // A release of 200 or more would start a boss attack on P2, which has
    // no enemies to start.
    g_PlayerCpu.start(SIDE_P1, 100.0f);
    const PLAYER *const player = &g_Players[SIDE_P1];
    int32_t held_frames = 0;
    bool released = false;
    for (int32_t i = 0; i < 600 && !released; i++) {
        RANDOM_STATE expected = *g_Random;
        RandomState_U32InRange(&expected, 4);
        const float charge = player->shots.charge;
        M_Run(1);
        if (player->input.held & BUTTONS_MASK_shoot) {
            held_frames++;
            continue;
        }
        released = held_frames > 0;
        if (released) {
            CHECK(charge >= 100.0f);
            CHECK(g_Random->generated >= expected.generated);
        }
    }
    CHECK(released);
    CHECK(held_frames >= 100);
    M_Teardown();
}
