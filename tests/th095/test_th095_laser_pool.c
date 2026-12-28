#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/laser_pool.h"
#include "th095/player.h"
#include "th095/render.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static const BUTTONS_SAMPLE m_Still = {};

static char *m_Directory;

// Loads Aya's files, whose bullet.anm the lasers draw from, and registers
// Aya and the pool.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    LaserPool_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(&m_Still);
        Buttons_Update();
        Chain_RunCalc();
    }
}

// Returns a line laser from x, y toward +x, 8 wide.
static LASER_SPAWN M_Line(
    const float x, const float y, const float length, const float speed)
{
    return (LASER_SPAWN) {
        .kind = LASER_LINE,
        .pos = { x, y, 0.0f },
        .max_length = length,
        .width = 8.0f,
        .speed = speed,
    };
}

TEST(a_line_laser_grows_to_its_length_and_then_flies)
{
    M_Setup("line");
    const LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 20.0f, 4.0f);
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 1);
    const LASER *const laser = g_LaserPool->first;
    CHECK_EQ_INT(laser->state, LASER_ON);
    CHECK(laser->traveled == 0.0f);
    M_Run(5);
    CHECK(laser->length == 20.0f);
    CHECK(laser->pos.x == 0.0f);
    M_Run(1);
    CHECK(laser->traveled == 4.0f);
    CHECK(laser->pos.x == 4.0f);
    M_Teardown();
}

TEST(a_line_laser_waits_through_a_photo_transition)
{
    M_Setup("transition");
    const LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 20.0f, 4.0f);
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 1);
    const LASER *const laser = g_LaserPool->first;
    M_Run(5);
    Anm_SetPhotoTransition(true);
    M_Run(3);
    CHECK(laser->traveled == 0.0f);
    Anm_SetPhotoTransition(false);
    M_Run(1);
    CHECK(laser->traveled == 4.0f);
    M_Teardown();
}

TEST(a_line_laser_stops_its_far_end_at_its_distance)
{
    M_Setup("distance");
    LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 20.0f, 4.0f);
    spawn.distance = 28.0f;
    LaserPool_Spawn(&spawn);
    const LASER *const laser = g_LaserPool->first;
    M_Run(7);
    CHECK(laser->length == 20.0f);
    CHECK(laser->traveled == 8.0f);
    M_Run(1);
    CHECK(laser->length == 16.0f);
    M_Run(3);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(a_line_laser_wholly_outside_the_play_area_is_freed)
{
    M_Setup("outside");
    LASER_SPAWN spawn = M_Line(196.0f, 100.0f, 4.0f, 4.0f);
    LaserPool_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(a_beam_waits_grows_holds_and_shrinks)
{
    M_Setup("beam");
    const LASER_SPAWN spawn = {
        .kind = LASER_BEAM,
        .pos = { 0.0f, 100.0f, 0.0f },
        .max_length = 100.0f,
        .length = 100.0f,
        .width = 8.0f,
        .speed = 8.0f,
        .turn_speed = 0.25f,
        .wait_frames = 2,
        .grow_frames = 4,
        .hold_frames = 2,
        .shrink_frames = 4,
    };
    LaserPool_Spawn(&spawn);
    const LASER *const laser = g_LaserPool->first;
    CHECK_EQ_INT(laser->state, LASER_WAITING);
    CHECK(laser->width == 2.0f);
    M_Run(3);
    CHECK_EQ_INT(laser->state, LASER_GROWING);
    CHECK(laser->angle == 0.75f);
    M_Run(2);
    CHECK(laser->width == 4.0f);
    M_Run(3);
    CHECK_EQ_INT(laser->state, LASER_ON);
    CHECK(laser->width == 8.0f);
    M_Run(2);
    CHECK_EQ_INT(laser->state, LASER_SHRINKING);
    M_Run(1);
    CHECK(laser->width == 4.0f);
    M_Run(2);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(a_laser_takes_another_sprite_and_hides_its_flare)
{
    M_Setup("sprite");
    const LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 8.0f, 100.0f);
    const int32_t id = LaserPool_Spawn(&spawn);
    LaserPool_SetSprite(id + 1, PLAYER_EFFECT_ANM_SLOT, 3);
    const LASER *const laser = g_LaserPool->first;
    CHECK(laser->flare.shown);
    LaserPool_SetSprite(id, PLAYER_EFFECT_ANM_SLOT, 3);
    CHECK_EQ_INT(laser->sprite.script_index, 3);
    CHECK_EQ_INT(laser->sprite.file, PLAYER_EFFECT_ANM_SLOT);
    CHECK(!laser->flare.shown);
    M_Teardown();
}

TEST(a_photo_cuts_a_line_laser_and_the_rest_flies_on)
{
    M_Setup("cut_line");
    // 120 long: pieces at 6, 18 to 102; the frame covers those at 54, 66.
    LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 120.0f, 4.0f);
    spawn.length = 120.0f;
    LaserPool_Spawn(&spawn);
    const VEC3 center = { 60.0f, 100.0f, 0.0f };
    const VEC3 size = { 20.0f, 20.0f, 0.0f };
    CHECK_EQ_INT(LaserPool_CountInRect(center, size), 2);
    LaserPool_SetClearRect(center, size);
    CHECK_EQ_INT(LaserPool_ClearRect(), 2);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    const LASER *const first = g_LaserPool->first;
    CHECK(first->length == 48.0f);
    CHECK(first->spawn.max_length == 48.0f);
    const LASER *const piece = first->next;
    CHECK(piece->pos.x == 72.0f);
    CHECK(piece->length == 36.0f);
    CHECK(piece->traveled == 0.01f);
    M_Teardown();
}

TEST(a_photo_covering_a_whole_line_laser_frees_it_two_updates_on)
{
    M_Setup("cut_all");
    LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 24.0f, 4.0f);
    spawn.length = 24.0f;
    LaserPool_Spawn(&spawn);
    const VEC3 center = { 0.0f, 100.0f, 0.0f };
    const VEC3 size = { 100.0f, 100.0f, 0.0f };
    CHECK_EQ_INT(LaserPool_CountInRect(center, size), 1);
    LaserPool_SetClearRect(center, size);
    CHECK_EQ_INT(LaserPool_ClearRect(), 1);
    CHECK_EQ_INT(g_LaserPool->first->cancelled, 1);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(a_laser_near_a_point_counts_2)
{
    M_Setup("near");
    LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 120.0f, 4.0f);
    spawn.length = 120.0f;
    LaserPool_Spawn(&spawn);
    // At most 8 wide, the band ends within 4 of y 100.
    CHECK_EQ_INT(LaserPool_CountNear((VEC3) { 60.0f, 105.0f, 0.0f }, 10.0f), 2);
    CHECK_EQ_INT(LaserPool_CountNear((VEC3) { 60.0f, 115.0f, 0.0f }, 10.0f), 0);
    CHECK_EQ_INT(
        LaserPool_CountNear((VEC3) { 129.0f, 100.0f, 0.0f }, 10.0f), 2);
    CHECK_EQ_INT(
        LaserPool_CountNear((VEC3) { 131.0f, 100.0f, 0.0f }, 10.0f), 0);
    M_Teardown();
}

TEST(a_laser_across_aya_hits_her_and_is_cut_at_her)
{
    M_Setup("hit");
    M_Run(61);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    const float y = g_Player->pos.y;
    LASER_SPAWN spawn = M_Line(-100.0f, y, 200.0f, 4.0f);
    spawn.length = 200.0f;
    LaserPool_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    // The 32-wide cut at x 0 takes the pieces at 90 and 102 along it.
    CHECK_EQ_INT(g_LaserPool->count, 2);
    CHECK(g_LaserPool->first->length == 84.0f);
    M_Teardown();
}

TEST(a_laser_after_one_that_hits_aya_flies_at_the_slowed_speed)
{
    M_Setup("hit_slows");
    M_Run(61);
    const float y = g_Player->pos.y;
    LASER_SPAWN hit = M_Line(-100.0f, y, 200.0f, 4.0f);
    hit.length = 200.0f;
    LaserPool_Spawn(&hit);
    LASER_SPAWN far = M_Line(0.0f, 100.0f, 20.0f, 4.0f);
    far.length = 20.0f;
    LaserPool_Spawn(&far);
    const LASER *const laser = g_LaserPool->last;
    M_Run(1);
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    CHECK(laser->pos.x == 2.0f);
    M_Teardown();
}

TEST(cancelling_all_removes_every_laser_at_the_next_update)
{
    M_Setup("cancel");
    const LASER_SPAWN spawn = M_Line(0.0f, 100.0f, 20.0f, 4.0f);
    LaserPool_Spawn(&spawn);
    LaserPool_Spawn(&spawn);
    LaserPool_CancelAll();
    CHECK_EQ_INT(g_LaserPool->first->state, LASER_REMOVED);
    CHECK_EQ_INT(g_LaserPool->last->state, LASER_REMOVED);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}
