#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/game_time.h"
#include "th10/laser_pool.h"
#include "th10/sound.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_SPRITE 3
#define M_STOP 63

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static char *m_Directory;

// Registers the pool with a bullet.anm whose script 0, type 0 in color 0,
// stops on an 8 by 16 sprite.
static void M_Register(const char *const case_name)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 16.0f);
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(anm, script, M_SPRITE, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, M_STOP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Player, 0, sizeof(fake_Player));
    Sound_Reset();
}

static void M_Teardown(void)
{
    LaserPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static bool M_Near(const float a, const float b)
{
    return fabsf(a - b) < 0.001f;
}

static LASER_SPAWN M_Line(void)
{
    return (LASER_SPAWN) {
        .kind = LASER_LINE,
        .pos = { 0.0f, 100.0f, 0.0f },
        .angle = MATH_PI / 2.0f,
        .speed = 4.0f,
        .max_length = 8.0f,
        .width = 10.0f,
    };
}

static LASER_SPAWN M_Beam(void)
{
    return (LASER_SPAWN) {
        .kind = LASER_BEAM,
        .pos = { 0.0f, 100.0f, 0.0f },
        .angle = MATH_PI / 2.0f,
        .length = 100.0f,
        .max_length = 100.0f,
        .width = 20.0f,
        .wait_frames = 2,
        .grow_frames = 4,
        .hold_frames = 3,
        .shrink_frames = 2,
    };
}

TEST(a_line_laser_grows_then_flies_until_its_distance)
{
    M_Register("th10/laser_pool/line");
    LASER_SPAWN spawn = M_Line();
    spawn.distance = 20.0f;
    const int32_t id = LaserPool_Spawn(&spawn);
    LASER *const laser = LaserPool_Find(id);
    CHECK(laser != nullptr);
    CHECK(laser->traveled == 0.0f);
    Chain_RunCalc();
    CHECK(M_Near(laser->length, 4.0f));
    Chain_RunCalc();
    CHECK(M_Near(laser->length, 8.0f));
    Chain_RunCalc();
    CHECK(M_Near(laser->pos.y, 104.0f));
    CHECK(M_Near(laser->traveled, 4.0f));
    // The flight shortens it once the distance runs out.
    for (int32_t i = 0; i < 2; i++) {
        Chain_RunCalc();
    }
    CHECK(M_Near(laser->traveled, 12.0f));
    CHECK(M_Near(laser->length, 8.0f));
    Chain_RunCalc();
    CHECK(M_Near(laser->length, 4.0f));
    Chain_RunCalc();
    CHECK(LaserPool_Find(id) == nullptr);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(the_sprite_stretches_its_width_across_and_its_height_along)
{
    M_Register("th10/laser_pool/stretch");
    const LASER_SPAWN spawn = M_Line();
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(M_Near(laser->length, 8.0f));
    CHECK(M_Near(laser->sprite.scale_x, 10.0f / 8.0f));
    CHECK(M_Near(laser->sprite.scale_y, 8.0f / 16.0f));
    M_Teardown();
}

TEST(a_beam_waits_grows_holds_and_shrinks)
{
    M_Register("th10/laser_pool/beam");
    const LASER_SPAWN spawn = M_Beam();
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    CHECK_EQ_INT(laser->state, LASER_WAITING);
    CHECK(laser->width == 2.0f);
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(laser->state, LASER_GROWING);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(M_Near(laser->width, 10.0f));
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(laser->state, LASER_ON);
    CHECK(laser->width == 20.0f);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(laser->state, LASER_SHRINKING);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(ids_count_up_and_the_pool_holds_256)
{
    M_Register("th10/laser_pool/ids");
    const LASER_SPAWN spawn = M_Beam();
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 1);
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 2);
    for (int32_t i = 2; i < LASER_COUNT; i++) {
        LaserPool_Spawn(&spawn);
    }
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 0);
    CHECK(LaserPool_Find(LASER_COUNT)->kind == LASER_BEAM);
    M_Teardown();
}

TEST(a_reset_frees_every_laser_and_keeps_the_ids_going)
{
    M_Register("th10/laser_pool/reset");
    const LASER_SPAWN spawn = M_Beam();
    LaserPool_Spawn(&spawn);
    LaserPool_Spawn(&spawn);
    LaserPool_Reset();
    CHECK_EQ_INT(g_LaserPool->count, 0);
    CHECK(g_LaserPool->first == nullptr);
    CHECK(g_LaserPool->last == nullptr);
    CHECK(LaserPool_Find(1) == nullptr);
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 3);
    M_Teardown();
}

TEST(cancel_takes_the_id_and_drops_items_only_to_items)
{
    M_Register("th10/laser_pool/cancel");
    const LASER_SPAWN beam = M_Beam();
    const int32_t id = LaserPool_Spawn(&beam);
    CHECK_EQ_INT(LaserPool_Cancel(id + 1), 0);
    CHECK_EQ_INT(LaserPool_Cancel(id), 8);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    CHECK_EQ_INT(LaserPool_CancelToItems(id), 8);
    CHECK_EQ_INT(fake_Item.spawn_count, 8);
    CHECK_EQ_INT(LaserPool_Find(id)->state, LASER_REMOVED);
    M_Teardown();
}

TEST(a_cut_circle_cuts_only_the_pieces_it_covers)
{
    M_Register("th10/laser_pool/cut_circle");
    const LASER_SPAWN beam = M_Beam();
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&beam));
    LASER_SPAWN other = M_Beam();
    other.pos.x = 100.0f;
    const LASER *const kept = LaserPool_Find(LaserPool_Spawn(&other));
    // Beyond the end of the first, and wide of the second.
    CHECK_EQ_INT(
        LaserPool_CutCircleToItems((VEC3) { 0.0f, 210.0f, 0.0f }, 5.0f), 0);
    // Piece 4 alone, at 54 along it; its neighbours are 12 away.
    const int32_t hits =
        LaserPool_CutCircleToItems((VEC3) { 0.0f, 154.0f, 0.0f }, 5.0f);
    CHECK_EQ_INT(hits, 1);
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    CHECK_EQ_INT(laser->cancelled, 0);
    CHECK(M_Near(laser->length, 48.0f));
    CHECK_EQ_INT(kept->cancelled, 0);
    CHECK(M_Near(kept->length, 100.0f));
    CHECK_EQ_INT(g_LaserPool->count, 3);
    M_Teardown();
}

TEST(cancelled_lasers_are_neither_cut_nor_cancelled_again)
{
    M_Register("th10/laser_pool/removed_skipped");
    const LASER_SPAWN beam = M_Beam();
    const int32_t id = LaserPool_Spawn(&beam);
    LaserPool_CancelAllToItems();
    CHECK_EQ_INT(fake_Item.spawn_count, 8);
    CHECK_EQ_INT(
        LaserPool_CutCircleToItems((VEC3) { 0.0f, 154.0f, 0.0f }, 5.0f), 0);
    LaserPool_CancelAllToItems();
    CHECK_EQ_INT(fake_Item.spawn_count, 8);
    CHECK_EQ_INT(LaserPool_Find(id)->state, LASER_REMOVED);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_Teardown();
}

TEST(a_line_laser_that_a_cut_left_too_short_is_cut_again)
{
    M_Register("th10/laser_pool/cut_short_again");
    LASER_SPAWN spawn = M_Line();
    spawn.length = 24.0f;
    spawn.max_length = 24.0f;
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    // Piece 1, at 18 along it, leaves piece 0, 12 long, too short to fly.
    CHECK_EQ_INT(LaserPool_CutCircle((VEC3) { 0.0f, 118.0f, 0.0f }, 5.0f), 1);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK_EQ_INT(laser->state, LASER_ON);
    CHECK_EQ_INT(LaserPool_CutCircle((VEC3) { 0.0f, 106.0f, 0.0f }, 5.0f), 1);
    M_Teardown();
}

TEST(a_cut_line_laser_keeps_its_first_piece_and_spawns_the_rest)
{
    M_Register("th10/laser_pool/cut_line");
    LASER_SPAWN spawn = M_Line();
    spawn.length = 120.0f;
    spawn.max_length = 120.0f;
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    // Pieces 4 and 5, at 54 and 66 along it, from y 154 to 166.
    const int32_t hits = LaserPool_CutRectToItems(
        (VEC3) { 0.0f, 160.0f, 0.0f }, (VEC3) { 20.0f, 20.0f, 0.0f });
    CHECK_EQ_INT(hits, 2);
    CHECK_EQ_INT(fake_Item.spawn_count, 2);
    CHECK(M_Near(laser->length, 48.0f));
    CHECK_EQ_INT(g_LaserPool->count, 2);
    const LASER *const piece = g_LaserPool->last;
    CHECK(M_Near(piece->pos.y, 172.0f));
    CHECK(M_Near(piece->length, 48.0f));
    CHECK(piece->speed == 4.0f);
    // It grows no further back to its 120, and flies instead.
    CHECK(M_Near(laser->max_length, 48.0f));
    Chain_RunCalc();
    CHECK(M_Near(laser->length, 48.0f));
    M_Teardown();
}

TEST(a_beam_cut_at_its_start_drops_to_nothing_and_sheds_the_rest)
{
    M_Register("th10/laser_pool/cut_beam");
    const LASER_SPAWN beam = M_Beam();
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&beam));
    const int32_t hits =
        LaserPool_CutCircle((VEC3) { 0.0f, 100.0f, 0.0f }, 10.0f);
    CHECK_EQ_INT(hits, 1);
    CHECK(laser->length == 0.0f);
    const LASER *const piece = g_LaserPool->last;
    CHECK_EQ_INT(piece->kind, LASER_LINE);
    CHECK(piece->speed == 8.0f);
    CHECK(M_Near(piece->pos.y, 112.0f));
    CHECK(M_Near(piece->length, 84.0f));
    CHECK(M_Near(piece->distance, 88.0f));
    M_Teardown();
}

TEST(a_line_laser_tests_the_player_and_grazes_every_5_frames)
{
    M_Register("th10/laser_pool/line_graze");
    LASER_SPAWN spawn = M_Line();
    spawn.length = 20.0f;
    spawn.max_length = 20.0f;
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    fake_Player.contact = PLAYER_CONTACT_GRAZE;
    for (int32_t i = 0; i < 10; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(fake_Player.laser_tests, 10);
    CHECK(fake_Player.laser.width == 5.0f);
    CHECK(M_Near(fake_Player.laser.length, 16.0f));
    CHECK(M_Near(fake_Player.laser.origin.y, laser->pos.y + 2.0f));
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_GRAZE);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], 2);
    M_Teardown();
}

TEST(a_hit_cuts_the_laser_at_the_player)
{
    M_Register("th10/laser_pool/line_hit");
    LASER_SPAWN spawn = M_Line();
    spawn.length = 20.0f;
    spawn.max_length = 20.0f;
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    fake_PlayerState.pos = (VEC3) { 0.0f, 120.0f, 0.0f };
    fake_Player.contact = PLAYER_CONTACT_HIT;
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Player.laser_tests, 1);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Teardown();
}

TEST(a_short_or_thin_line_laser_skips_the_test)
{
    M_Register("th10/laser_pool/line_short");
    const LASER_SPAWN short_line = M_Line();
    LaserPool_Spawn(&short_line);
    LASER_SPAWN thin = M_Line();
    thin.length = 20.0f;
    thin.max_length = 20.0f;
    thin.width = 3.0f;
    LaserPool_Spawn(&thin);
    for (int32_t i = 0; i < 2; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(fake_Player.laser_tests, 0);
    M_Teardown();
}

TEST(a_beam_tests_the_player_while_it_grows_and_holds)
{
    M_Register("th10/laser_pool/beam_hit");
    LASER_SPAWN spawn = M_Beam();
    spawn.width = 50.0f;
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Player.laser_tests, 0);
    int32_t frames = 0;
    Chain_RunCalc();
    while (laser->state != LASER_SHRINKING && frames < 20) {
        frames++;
        CHECK_EQ_INT(fake_Player.laser_tests, frames);
        Chain_RunCalc();
    }
    CHECK_EQ_INT(frames, 7);
    CHECK_EQ_INT(fake_Player.laser_tests, 7);
    CHECK(M_Near(fake_Player.laser.width, 28.0f));
    CHECK(M_Near(fake_Player.laser.length, 80.0f));
    M_Teardown();
}

static void M_Update(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

TEST(accelerate_adds_to_the_speed_and_turns_along_the_velocity)
{
    M_Register("th10/laser_pool/accelerate");
    LASER_SPAWN spawn = M_Line();
    spawn.commands[0] = (BULLET_COMMAND) {
        .args = { 1.0f, 0.0f },
        .frames = 2,
        .flag = BULLET_FLAG_ACCELERATE,
    };
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    M_Update(2);
    CHECK_EQ_INT((int32_t)laser->running, BULLET_FLAG_ACCELERATE);
    CHECK(laser->speed == 6.0f);
    CHECK(M_Near(laser->velocity.x, 2.0f));
    CHECK(M_Near(laser->velocity.y, 4.0f));
    CHECK(M_Near(laser->angle, atan2f(4.0f, 2.0f)));
    M_Update(1);
    CHECK_EQ_INT((int32_t)laser->running, 0);
    CHECK(laser->speed == 6.0f);
    M_Teardown();
}

TEST(turn_slows_the_laser_then_turns_it_at_the_new_speed)
{
    M_Register("th10/laser_pool/turn");
    LASER_SPAWN spawn = M_Line();
    spawn.commands[0] = (BULLET_COMMAND) {
        .args = { 0.5f, 2.0f },
        .frames = 2,
        .count = 1,
        .flag = BULLET_FLAG_TURN,
    };
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    M_Update(2);
    CHECK(M_Near(laser->velocity.y, 2.0f));
    M_Update(1);
    CHECK_EQ_INT((int32_t)laser->running, 0);
    CHECK(M_Near(laser->angle, MATH_PI / 2.0f + 0.5f));
    CHECK(laser->speed == 2.0f);
    M_Teardown();
}

TEST(a_wait_holds_the_next_command_which_can_set_the_id)
{
    M_Register("th10/laser_pool/wait");
    LASER_SPAWN spawn = M_Line();
    spawn.commands[0] = (BULLET_COMMAND) {
        .frames = 2,
        .flag = BULLET_FLAG_WAIT,
    };
    spawn.commands[1] = (BULLET_COMMAND) {
        .frames = 77,
        .flag = BULLET_FLAG_SET_TURNS,
    };
    const int32_t id = LaserPool_Spawn(&spawn);
    M_Update(3);
    CHECK(LaserPool_Find(id) != nullptr);
    M_Update(1);
    CHECK(LaserPool_Find(id) == nullptr);
    CHECK(LaserPool_Find(77) != nullptr);
    M_Update(1);
    CHECK_EQ_INT(LaserPool_Find(77)->next_command, 2);
    M_Teardown();
}

TEST(a_bounce_spawns_the_laser_again_off_the_edge_its_head_reaches)
{
    M_Register("th10/laser_pool/bounce");
    LASER_SPAWN spawn = M_Line();
    spawn.pos.y = 440.0f;
    spawn.max_length = 20.0f;
    spawn.commands[0] = (BULLET_COMMAND) {
        .args = { -1.0f, 0.0f },
        .frames = 1,
        .flag = BULLET_FLAG_BOUNCE_ALL,
    };
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&spawn));
    M_Update(2);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_Update(1);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    CHECK_EQ_INT((int32_t)laser->running, 0);
    const LASER *const bounce = g_LaserPool->last;
    CHECK(M_Near(bounce->pos.y, 448.0f));
    CHECK(M_Near(bounce->angle, -MATH_PI / 2.0f));
    CHECK(bounce->speed == 4.0f);
    // The bounce took the command's count, and does not bounce again.
    CHECK_EQ_INT(bounce->spawn.commands[0].frames, 0);
    M_Update(1);
    CHECK_EQ_INT((int32_t)bounce->running, 0);
    M_Teardown();
}

TEST(free_all_frees_the_lasers_at_the_next_update_without_cancels)
{
    M_Register("th10/laser_pool/free_all");
    const LASER_SPAWN beam = M_Beam();
    LASER *const laser = LaserPool_Find(LaserPool_Spawn(&beam));
    LaserPool_Spawn(&beam);
    LaserPool_FreeAll();
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}
