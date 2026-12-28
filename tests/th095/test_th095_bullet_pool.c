#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/player.h"
#include "th095/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/angle.h"
#include "stg/chain.h"

#include <math.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static const BUTTONS_SAMPLE m_Still = {};

static char *m_Directory;

// Loads Aya's files, whose bullet.anm the bullets draw from, and registers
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
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    ItemPool_Remove();
    BulletPool_Remove();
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
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

// Returns a shooter of one still bullet of type 0 at x, y.
static BULLET_SHOOTER M_Shooter(const float x, const float y)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = (VEC3) { x, y, 0.0f };
    shooter.aim = BULLET_AIM_RING;
    shooter.columns = 1;
    shooter.rows = 1;
    return shooter;
}

static int32_t M_CountState(const BULLET_STATE state)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state == state;
    }
    return count;
}

TEST(a_ring_fires_columns_by_rows_slowing_from_speed1_to_speed2)
{
    M_Setup("ring");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.columns = 4;
    shooter.rows = 2;
    shooter.speed1 = 2.0f;
    shooter.speed2 = 1.0f;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_CountState(BULLET_FLYING), 8);
    const BULLET *const bullets = g_BulletPool->bullets;
    CHECK(bullets[0].angle == 0.0f);
    CHECK(bullets[0].speed == 2.0f);
    CHECK(bullets[1].angle == Angle_AddNormalize(MATH_TWO_PI / 4.0f, 0.0f));
    CHECK(bullets[4].speed == 1.5f);
    CHECK(bullets[0].pos.z == 0.1f);
    CHECK(bullets[0].hitbox_size.x == 4.0f);
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, 8);
    CHECK(bullets[0].pos.x == 2.0f);
    CHECK(bullets[0].pos.y == 100.0f);
    M_Teardown();
}

TEST(a_fan_spreads_its_columns_about_angle1)
{
    M_Setup("fan");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.aim = BULLET_AIM_FAN;
    shooter.columns = 3;
    shooter.angle1 = 1.0f;
    shooter.angle2 = 0.25f;
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullets = g_BulletPool->bullets;
    CHECK(bullets[0].angle == 1.0f);
    CHECK(bullets[1].angle == 0.75f);
    CHECK(bullets[2].angle == 1.25f);
    M_Teardown();
}

TEST(a_bullet_leaving_the_play_area_by_its_sprite_size_is_freed)
{
    M_Setup("cull");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 10.0f);
    shooter.angle1 = -MATH_HALF_PI;
    shooter.speed1 = 10.0f;
    BulletPool_FirePattern(&shooter);
    // The sprite of bullet.anm is 64 high: the bullet is freed at y -64.
    M_Run(7);
    CHECK_EQ_INT(g_BulletPool->count, 1);
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, 0);
    CHECK_EQ_INT(M_CountState(BULLET_FREE), BULLET_COUNT);
    M_Teardown();
}

TEST(a_bullet_touching_aya_hits_her_and_fades)
{
    M_Setup("hit");
    M_Run(61);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    BULLET_SHOOTER shooter = M_Shooter(g_Player->pos.x, g_Player->pos.y);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FADING);
    M_Teardown();
}

TEST(a_bullet_away_from_aya_misses_her)
{
    M_Setup("miss");
    M_Run(61);
    BULLET_SHOOTER shooter = M_Shooter(150.0f, 100.0f);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FLYING);
    M_Teardown();
}

TEST(the_accelerate_command_adds_its_speed_for_its_frames)
{
    M_Setup("accelerate");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.speed1 = 1.0f;
    shooter.flags = BULLET_FLAG_ACCELERATE;
    shooter.commands[0] = (BULLET_COMMAND) {
        .args = { 0.5f, -999.0f },
        .frames = 2,
        .flag = BULLET_FLAG_ACCELERATE,
    };
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK(bullet->running == BULLET_FLAG_ACCELERATE);
    M_Run(1);
    CHECK(bullet->speed == 1.5f);
    CHECK(bullet->velocity.x == 1.5f);
    M_Run(1);
    CHECK(bullet->speed == 2.0f);
    M_Run(1);
    CHECK(bullet->speed == 2.0f);
    CHECK(bullet->running == 0);
    M_Teardown();
}

TEST(the_turn_to_command_slows_to_a_stop_then_takes_its_angle)
{
    M_Setup("turn_to");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.speed1 = 2.0f;
    shooter.flags = BULLET_FLAG_TURN_TO;
    shooter.commands[0] = (BULLET_COMMAND) {
        .args = { MATH_HALF_PI, 3.0f },
        .frames = 2,
        .count = 1,
        .flag = BULLET_FLAG_TURN_TO,
    };
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    M_Run(1);
    CHECK(bullet->velocity.x == 2.0f);
    M_Run(1);
    CHECK(bullet->velocity.x == 1.0f);
    M_Run(1);
    CHECK(bullet->angle == MATH_HALF_PI);
    CHECK(bullet->speed == 3.0f);
    CHECK(fabsf(bullet->velocity.y - 3.0f) < 1e-5f);
    CHECK(bullet->running == 0);
    M_Teardown();
}

TEST(the_fire_command_fires_a_pattern_from_the_bullet)
{
    M_Setup("fire");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.flags = BULLET_FLAG_FIRE;
    // A ring of two, at speed 1, that starts at command 2, which is empty.
    shooter.commands[0] = (BULLET_COMMAND) {
        .args = { 1.0f, 1.0f },
        .frames = (int32_t)((BULLET_AIM_RING << 24) | 2),
        .count = 2,
        .flag = BULLET_FLAG_FIRE,
    };
    shooter.commands[1] = (BULLET_COMMAND) { .frames = 1 };
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_CountState(BULLET_FLYING), 3);
    CHECK(g_BulletPool->bullets[1].speed == 1.0f);
    CHECK(g_BulletPool->bullets[0].next_command == 2);
    M_Teardown();
}

TEST(a_full_pool_fires_no_more)
{
    M_Setup("full");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.columns = BULLET_COUNT + 1;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_CountState(BULLET_FLYING), BULLET_COUNT);
    M_Teardown();
}

TEST(a_photo_captures_and_clears_the_bullets_that_touch_its_frame)
{
    M_Setup("capture");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    BulletPool_FirePattern(&shooter);
    shooter.pos.x = 100.0f;
    BulletPool_FirePattern(&shooter);
    // The frame reaches x 25, as does the box of the bullet at 27.
    shooter.pos.x = 27.0f;
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullets = g_BulletPool->bullets;
    const VEC3 center = { 0.0f, 100.0f, 0.0f };
    const VEC3 size = { 50.0f, 50.0f, 0.0f };
    const BULLET *const first = BulletPool_CaptureRect(center, size);
    CHECK(first == &bullets[0]);
    CHECK(first->next_captured == &bullets[2]);
    CHECK(bullets[2].next_captured == nullptr);
    BulletPool_SetClearRect(center, size);
    BulletPool_ClearRect();
    CHECK_EQ_INT(bullets[0].state, BULLET_FREE);
    CHECK_EQ_INT(bullets[1].state, BULLET_FLYING);
    CHECK_EQ_INT(bullets[2].state, BULLET_FREE);
    // Each cleared bullet drops a charge item where it was.
    CHECK(g_ItemPool->items[0].active);
    CHECK(g_ItemPool->items[1].active);
    CHECK(!g_ItemPool->items[2].active);
    CHECK(g_ItemPool->items[1].pos.x == bullets[2].pos.x);
    M_Teardown();
}

// Large bullets of colours 4 and 15 read past the four large colours,
// into the words that follow them, for their bursts and items.
TEST(a_cleared_large_bullet_past_the_four_colours_reads_on)
{
    M_Setup("large_colour");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.color = 4;
    BulletPool_FirePattern(&shooter);
    shooter.color = 15;
    BulletPool_FirePattern(&shooter);
    ANM_SPRITE large = *g_BulletPool->bullets[0].vm.sprite_data;
    large.width = 64.0f;
    for (int32_t i = 0; i < 2; i++) {
        BULLET *const bullet = (BULLET *)&g_BulletPool->bullets[i];
        bullet->vm.sprite_data = &large;
    }
    const VEC3 center = { 0.0f, 100.0f, 0.0f };
    const VEC3 size = { 50.0f, 50.0f, 0.0f };
    BulletPool_SetClearRect(center, size);
    BulletPool_ClearRect();
    CHECK(g_ItemPool->items[0].active);
    CHECK(g_ItemPool->items[0].vm.color == COLOR_ARGB(0x00, 0x41, 0x15, 0xa0));
    CHECK(g_ItemPool->items[1].active);
    CHECK(g_ItemPool->items[1].vm.color == COLOR_ARGB(0x00, 0x41, 0x36, 0x20));
    M_Teardown();
}

TEST(a_bullet_with_a_corner_near_aya_counts_by_its_width)
{
    M_Setup("near");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    const VEC3 half = Vec3_Scale(bullet->hitbox_size, 0.5f);
    const VEC3 corner = Vec3_Add(bullet->pos, half);
    CHECK_EQ_INT(
        BulletPool_CountNear(
            Vec3_Add(corner, (VEC3) { 3.0f, 4.0f, 0.0f }), 5.0f),
        1);
    CHECK_EQ_INT(
        BulletPool_CountNear(
            Vec3_Add(corner, (VEC3) { 3.0f, 4.1f, 0.0f }), 5.0f),
        0);
    M_Teardown();
}

TEST(fading_all_fades_the_flying_bullets)
{
    M_Setup("fade");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    shooter.columns = 2;
    BulletPool_FirePattern(&shooter);
    BulletPool_FadeAll();
    CHECK_EQ_INT(M_CountState(BULLET_FADING), 2);
    CHECK_EQ_INT(g_BulletPool->bullets[0].vm.pending_interrupt, 1);
    M_Teardown();
}

// Fires a bullet at x, 100 flying right at speed 1, tagged tag.
static const BULLET *M_FireTagged(const float x, const int32_t tag)
{
    BULLET_SHOOTER shooter = M_Shooter(x, 100.0f);
    shooter.speed1 = 1.0f;
    shooter.flags = BULLET_FLAG_TAG;
    shooter.commands[0] = (BULLET_COMMAND) {
        .frames = tag,
        .flag = BULLET_FLAG_TAG,
    };
    const int32_t first = g_BulletPool->next_bullet;
    BulletPool_FirePattern(&shooter);
    return &g_BulletPool->bullets[first];
}

TEST(redirecting_turns_the_tagged_bullets_until_restored)
{
    M_Setup("redirect");
    const BULLET *const tagged = M_FireTagged(-50.0f, 5);
    const BULLET *const other = M_FireTagged(50.0f, 6);
    CHECK_EQ_INT(tagged->tag, 5);
    BulletPool_RedirectTagged(5, MATH_HALF_PI, 2.0f, false);
    CHECK(tagged->harmless && tagged->unphotographed);
    CHECK(tagged->velocity.y == 2.0f);
    CHECK(!tagged->vm.follow_heading);
    CHECK(!other->harmless && !other->unphotographed);
    CHECK(other->velocity.x == 1.0f);
    BulletPool_RestoreAll();
    CHECK(!tagged->harmless && !tagged->unphotographed);
    CHECK(tagged->velocity.x == 1.0f && tagged->velocity.y == 0.0f);
    M_Teardown();
}

TEST(bullets_stay_through_a_photo_transition_and_are_counted)
{
    M_Setup("transition");
    const BULLET *const bullet = M_FireTagged(0.0f, 5);
    Anm_SetPhotoTransition(true);
    M_Run(3);
    CHECK(bullet->pos.x == 0.0f);
    CHECK_EQ_INT(g_BulletPool->count, 1);
    Anm_SetPhotoTransition(false);
    M_Run(1);
    CHECK(bullet->pos.x != 0.0f);
    M_Teardown();
}

TEST(resetting_stops_the_tagged_bullets_behaviors)
{
    M_Setup("reset_tagged");
    const BULLET *const tagged = M_FireTagged(0.0f, 5);
    const BULLET *const other = M_FireTagged(0.0f, 6);
    BulletPool_ResetTagged(5);
    CHECK_EQ_INT(tagged->flags, 0);
    CHECK_EQ_INT(tagged->running, 0);
    CHECK(tagged->speed == 4.5f);
    CHECK(tagged->velocity.x == 4.5f);
    CHECK(other->velocity.x == 1.0f);
    M_Teardown();
}

TEST(a_turned_bullet_dims_and_fading_in_restores_its_alpha)
{
    M_Setup("turn_tagged");
    const BULLET *const bullet = M_FireTagged(0.0f, 5);
    BulletPool_RedirectTagged(5, 0.0f, -999.0f, true);
    CHECK(bullet->velocity.x == 1.0f);
    CHECK_EQ_INT(bullet->vm.interp_end[ANM_INTERP_ALPHA].current, 1);
    CHECK_EQ_INT(bullet->vm.color_goal >> 24, 0x40);
    BulletPool_FadeInTagged(5);
    CHECK_EQ_INT(bullet->vm.interp_end[ANM_INTERP_ALPHA].current, 30);
    CHECK_EQ_INT(bullet->vm.color_start >> 24, 0x40);
    CHECK_EQ_INT(bullet->vm.color_goal >> 24, 0xff);
    M_Teardown();
}
