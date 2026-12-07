#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th06/anm_builder.h"
#include "tests/th06/fakes/fake.h"
#include "tests/th06/th06_data.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/bullet_pool.h"
#include "th06/data.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/item_pool.h"
#include "th06/player.h"
#include "th06/playfield.h"
#include "th06/session.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/random.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#define M_FIRST_SCRIPT 0x215
#define M_TOUCH_X 50.0f
#define M_NO_TOUCH -1.0f

static char *m_Directory;
static int32_t m_ClearCount; // the bullet clears that the items asked for

static void M_Setup(void)
{
    Random_Seed(7);
    Anm_Init(&g_HeapAllocator);
    Ascii_Reset();
    GameTime_Freeze(false);
    Playfield_Reset();
    Session_Reset();
    Session_SetRank(10);
    SESSION session = *g_Session;
    session.rank.max = 99;
    Session_Restore(&session);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.pos.y = 400.0f;
    m_ClearCount = 0;
    fake_Gui = (FAKE_GUI) {};
    fake_Player = (FAKE_PLAYER) {};
    fake_Player.touch_x = M_NO_TOUCH;
    fake_Player.angle_from = 1.0f;
    ItemPool_Reset();
}

static void M_Teardown(void)
{
    Anm_Shutdown();
}

static void M_Frame(void)
{
    fake_Player.graze_box_count = 0;
    while (ItemPool_Update().clear_bullets) {
        m_ClearCount++;
    }
    for (int32_t i = 0; i < MIN(fake_Player.graze_box_count, ITEM_COUNT); i++) {
        const VEC3 size = fake_Player.graze_box_size[i];
        CHECK(size.x == 16.0f && size.y == 16.0f && size.z == 16.0f);
    }
}

static void M_FillPool(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ItemPool_Spawn(
            (VEC3) { (float)i, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    }
}

static void M_Free(const float x)
{
    fake_Player.touch_x = x;
    M_Frame();
    fake_Player.touch_x = M_NO_TOUCH;
}

// Drops an item at the touch line and collects it in one frame. Returns
// where it was collected.
static VEC3 M_Collect(const ITEM_TYPE type, const float y)
{
    ItemPool_Spawn((VEC3) { M_TOUCH_X, y, 0.0f }, type, ITEM_FALLING);
    fake_Player.touch_x = M_TOUCH_X;
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 1);
    fake_Player.touch_x = M_NO_TOUCH;
    const VEC3 pos = fake_Player.graze_box_pos[0];
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 0);
    return pos;
}

TEST(a_falling_item_accelerates_to_three_and_falls_out)
{
    M_Setup();
    ItemPool_Spawn((VEC3) { 10.0f, 100.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    float y = 100.0f;
    float speed = -2.2f;
    int32_t frames = 0;
    while (true) {
        y += speed;
        M_Frame();
        if (y >= 448.0f + 16.0f) {
            break;
        }
        CHECK_EQ_INT(fake_Player.graze_box_count, 1);
        CHECK(
            fake_Player.graze_box_pos[0].x == 10.0f
            && fake_Player.graze_box_pos[0].y == y);
        if (speed < 3.0f) {
            speed += 0.03f;
        } else {
            speed = 3.0f;
        }
        frames++;
    }
    CHECK_EQ_INT(fake_Player.graze_box_count, 0);
    CHECK(speed == 3.0f);
    CHECK(frames > 200);
    M_Teardown();
}

TEST(an_item_falls_out_at_sixteen_below_the_play_area)
{
    M_Setup();
    const float y = 100.0f + -2.2f;
    Playfield_SetArea((PLAY_RECT) { 32.0f, 16.0f, 384.0f, y - 16.0f });
    CHECK(g_Playfield->area.height + 16.0f == y);
    ItemPool_Spawn((VEC3) { 10.0f, 100.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 0);
    CHECK_EQ_INT(g_Session->rank.value, 9);
    CHECK_EQ_INT(g_Session->rank.sub, 97);
    M_Frame();
    CHECK_EQ_INT(g_Session->rank.sub, 97);
    M_Teardown();
}

TEST(an_item_above_the_fall_out_line_stays)
{
    M_Setup();
    const float y = 100.0f + -2.2f;
    Playfield_SetArea(
        (PLAY_RECT) { 32.0f, 16.0f, 384.0f, nextafterf(y - 16.0f, 1000.0f) });
    CHECK(g_Playfield->area.height + 16.0f > y);
    ItemPool_Spawn((VEC3) { 10.0f, 100.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 1);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    M_Teardown();
}

TEST(a_thrown_item_flies_to_a_random_target_then_falls)
{
    M_Setup();
    RANDOM_STATE expected = *g_Random;
    ItemPool_Spawn((VEC3) { 200.0f, 300.0f, 0.0f }, ITEM_POWER, ITEM_THROWN);
    const float tx = RandomReference_F32(&expected) * 288.0f + 48.0f;
    const float ty = RandomReference_F32(&expected) * 192.0f - 64.0f;
    CHECK(g_Random->seed == expected.seed);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    float x = 0.0f;
    float y = 0.0f;
    for (int32_t frame = 0; frame < 60; frame++) {
        M_Frame();
        const float t = (float)frame / 60.0f;
        x = t * tx + 200.0f * (1.0f - t);
        y = t * ty + 300.0f * (1.0f - t);
        CHECK_EQ_INT(fake_Player.graze_box_count, 1);
        CHECK(
            fake_Player.graze_box_pos[0].x == x
            && fake_Player.graze_box_pos[0].y == y);
    }
    M_Frame();
    CHECK(
        fake_Player.graze_box_pos[0].x == x
        && fake_Player.graze_box_pos[0].y == y);
    M_Frame();
    CHECK(
        fake_Player.graze_box_pos[0].x == x
        && fake_Player.graze_box_pos[0].y == y + 0.03f);
    M_Teardown();
}

TEST(a_thrown_item_does_not_fall_out_in_flight)
{
    M_Setup();
    ItemPool_Spawn((VEC3) { 200.0f, 1000.0f, 0.0f }, ITEM_POWER, ITEM_THROWN);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 1);
    CHECK(fake_Player.graze_box_pos[0].y == 1000.0f);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    M_Teardown();
}

TEST(a_thrown_item_never_homes_at_full_power)
{
    M_Setup();
    Session_SetPower(128);
    fake_PlayerState.pos.y = 0.0f;
    ItemPool_Spawn((VEC3) { 200.0f, 300.0f, 0.0f }, ITEM_POWER, ITEM_THROWN);
    for (int32_t frame = 0; frame < 80; frame++) {
        M_Frame();
    }
    CHECK_EQ_INT(fake_Player.graze_box_count, 1);
    CHECK_EQ_INT(fake_Player.angle_from_count, 0);
    M_Teardown();
}

TEST(full_power_above_the_line_makes_items_home_for_good)
{
    M_Setup();
    Session_SetPower(128);
    fake_PlayerState.pos.y = 127.5f;
    fake_Player.angle_from = 2.0f;
    ItemPool_Spawn((VEC3) { 10.0f, 300.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    float vx;
    float vy;
    X87_SinCosScale(2.0f, 8.0f, &vx, &vy);
    M_Frame();
    CHECK_EQ_INT(fake_Player.angle_from_count, 1);
    CHECK(
        fake_Player.angle_from_pos.x == 10.0f
        && fake_Player.angle_from_pos.y == 300.0f);
    CHECK(
        fake_Player.graze_box_pos[0].x == 10.0f + vx
        && fake_Player.graze_box_pos[0].y == 300.0f + vy);
    const VEC3 last = fake_Player.graze_box_pos[0];
    fake_PlayerState.pos.y = 300.0f;
    M_Frame();
    CHECK_EQ_INT(fake_Player.angle_from_count, 2);
    CHECK(
        fake_Player.graze_box_pos[0].x == last.x + vx
        && fake_Player.graze_box_pos[0].y == last.y + vy);
    M_Teardown();
}

TEST(items_do_not_home_at_the_line)
{
    M_Setup();
    Session_SetPower(128);
    fake_PlayerState.pos.y = 128.0f;
    ItemPool_Spawn((VEC3) { 10.0f, 300.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.angle_from_count, 0);
    M_Teardown();
}

TEST(items_do_not_home_below_full_power)
{
    M_Setup();
    Session_SetPower(127);
    fake_PlayerState.pos.y = 0.0f;
    ItemPool_Spawn((VEC3) { 10.0f, 300.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.angle_from_count, 0);
    M_Teardown();
}

TEST(collect_all_makes_every_item_home)
{
    M_Setup();
    ItemPool_Spawn((VEC3) { 10.0f, 300.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn((VEC3) { 20.0f, 300.0f, 0.0f }, ITEM_POWER, ITEM_THROWN);
    ItemPool_CollectAll();
    M_Frame();
    CHECK_EQ_INT(fake_Player.angle_from_count, 2);
    M_Teardown();
}

TEST(a_death_drops_a_big_power_item_and_five_power_items)
{
    M_Setup();
    ItemPool_DropDeathItems((VEC3) { 10.0f, 20.0f, 0.0f }, false);
    const ITEM *const items = ItemPool_GetSlots();
    CHECK_EQ_INT(items[0].type, ITEM_BIG_POWER);
    for (int32_t i = 1; i < 6; i++) {
        CHECK_EQ_INT(items[i].type, ITEM_POWER);
    }
    CHECK_EQ_INT(items[5].state, ITEM_THROWN);
    CHECK(items[0].pos.x == 10.0f && items[0].pos.y == 20.0f);
    CHECK(!items[6].active);
    M_Teardown();
}

TEST(the_last_death_drops_five_full_power_items)
{
    M_Setup();
    ItemPool_DropDeathItems((VEC3) { 10.0f, 20.0f, 0.0f }, true);
    const ITEM *const items = ItemPool_GetSlots();
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(items[i].type, ITEM_FULL_POWER);
    }
    CHECK(!items[5].active);
    M_Teardown();
}

TEST(a_full_pool_drops_nothing)
{
    M_Setup();
    M_FillPool();
    const int32_t generated = g_Random->generated;
    ItemPool_Spawn((VEC3) { 1000.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_THROWN);
    CHECK_EQ_INT(g_Random->generated, generated);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, ITEM_COUNT);
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        CHECK(fake_Player.graze_box_pos[i].x == (float)i);
    }
    M_Teardown();
}

TEST(a_spawn_takes_the_slot_after_the_last_used)
{
    M_Setup();
    for (int32_t i = 0; i < 3; i++) {
        ItemPool_Spawn(
            (VEC3) { (float)i, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    }
    M_Free(0.0f);
    ItemPool_Spawn((VEC3) { 3.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 3);
    CHECK(fake_Player.graze_box_pos[0].x == 1.0f);
    CHECK(fake_Player.graze_box_pos[2].x == 3.0f);
    M_Teardown();
}

TEST(a_spawn_wraps_to_the_first_free_slot)
{
    M_Setup();
    M_FillPool();
    M_Free(5.0f);
    ItemPool_Spawn((VEC3) { 1000.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, ITEM_COUNT);
    CHECK(fake_Player.graze_box_pos[5].x == 1000.0f);
    M_Teardown();
}

TEST(a_spawn_searches_past_the_end_of_the_pool)
{
    M_Setup();
    M_FillPool();
    M_Free(3.0f);
    ItemPool_Spawn((VEC3) { 1000.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Free(0.0f);
    ItemPool_Spawn((VEC3) { 2000.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, ITEM_COUNT);
    CHECK(fake_Player.graze_box_pos[0].x == 2000.0f);
    CHECK(fake_Player.graze_box_pos[3].x == 1000.0f);
    M_Teardown();
}

TEST(a_spawn_finds_a_free_slot_just_before_the_start)
{
    M_Setup();
    M_FillPool();
    M_Free((float)(ITEM_COUNT - 1));
    ItemPool_Spawn((VEC3) { 1000.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, ITEM_COUNT);
    CHECK(fake_Player.graze_box_pos[ITEM_COUNT - 1].x == 1000.0f);
    M_Teardown();
}

TEST(reset_removes_every_item)
{
    M_Setup();
    for (int32_t i = 0; i < 3; i++) {
        ItemPool_Spawn(
            (VEC3) { (float)i, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    }
    ItemPool_Reset();
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_box_count, 0);
    M_Teardown();
}

TEST(a_power_item_below_full_power_adds_one_power)
{
    M_Setup();
    Session_SetPower(10);
    Session_SetPowerItemCombo(5);
    M_Collect(ITEM_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power, 11);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 0);
    CHECK_EQ_INT(g_Session->score.value, 10);
    CHECK_EQ_INT(g_Session->rank.sub, 1);
    CHECK_EQ_INT(m_ClearCount, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup, 1);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[0], 0);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[1], 1);
    M_Teardown();
}

TEST(the_update_stops_after_the_item_that_fills_the_power)
{
    M_Setup();
    Session_SetPower(127);
    ItemPool_Spawn(
        (VEC3) { M_TOUCH_X, 300.0f, 0.0f }, ITEM_POWER, ITEM_FALLING);
    ItemPool_Spawn(
        (VEC3) { M_TOUCH_X, 300.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    fake_Player.touch_x = M_TOUCH_X;
    fake_Player.graze_box_count = 0;
    const ITEM *const items = ItemPool_GetSlots();
    CHECK(ItemPool_Update().clear_bullets);
    CHECK_EQ_INT(fake_Player.graze_box_count, 1);
    CHECK(items[0].active);
    CHECK(items[1].active);
    CHECK(!ItemPool_Update().clear_bullets);
    CHECK_EQ_INT(fake_Player.graze_box_count, 2);
    CHECK(!items[0].active);
    CHECK(!items[1].active);
    M_Teardown();
}

TEST(reaching_full_power_clears_the_bullets)
{
    M_Setup();
    Session_SetPower(127);
    M_Collect(ITEM_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power, 128);
    CHECK_EQ_INT(m_ClearCount, 1);
    CHECK_EQ_INT(fake_Gui.full_power_popup_count, 1);
    CHECK_EQ_INT(g_Session->score.value, 10);
    CHECK_EQ_INT(g_AsciiText->popups[0].digit_count, 1);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[0], 10);
    CHECK_EQ_INT(
        g_AsciiText->popups[0].color, COLOR_ARGB(0xff, 0x80, 0xc0, 0xff));
    M_Teardown();
}

TEST(a_power_item_at_full_power_scores_by_the_combo)
{
    M_Setup();
    Session_SetPower(128);
    Session_SetPowerItemCombo(0);
    M_Collect(ITEM_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 1);
    CHECK_EQ_INT(g_Session->score.value, 20);
    CHECK_EQ_INT(g_Session->rank.sub, 1);
    CHECK_EQ_INT(m_ClearCount, 0);
    M_Teardown();
}

TEST(the_power_item_combo_stops_at_thirty)
{
    M_Setup();
    Session_SetPower(128);
    Session_SetPowerItemCombo(30);
    M_Collect(ITEM_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 30);
    CHECK_EQ_INT(g_Session->score.value, 51200);
    M_Teardown();
}

TEST(a_negative_power_item_combo_takes_the_last_bonus)
{
    M_Setup();
    Session_SetPower(128);
    Session_SetPowerItemCombo(-5);
    M_Collect(ITEM_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 30);
    CHECK_EQ_INT(g_Session->score.value, 51200);
    M_Teardown();
}

TEST(a_big_power_item_keeps_the_combo_and_the_rank)
{
    M_Setup();
    Session_SetPower(10);
    Session_SetPowerItemCombo(5);
    M_Collect(ITEM_BIG_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power, 18);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 5);
    CHECK_EQ_INT(g_Session->score.value, 10);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    CHECK_EQ_INT(m_ClearCount, 0);
    M_Teardown();
}

TEST(a_big_power_item_stops_at_full_power)
{
    M_Setup();
    Session_SetPower(125);
    M_Collect(ITEM_BIG_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power, 128);
    CHECK_EQ_INT(m_ClearCount, 1);
    CHECK_EQ_INT(fake_Gui.full_power_popup_count, 1);
    M_Teardown();
}

TEST(a_big_power_item_at_full_power_adds_eight_to_the_combo)
{
    M_Setup();
    Session_SetPower(128);
    Session_SetPowerItemCombo(5);
    M_Collect(ITEM_BIG_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 13);
    CHECK_EQ_INT(g_Session->score.value, 500);
    Session_SetPowerItemCombo(25);
    M_Collect(ITEM_BIG_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 30);
    CHECK_EQ_INT(g_Session->score.value, 500 + 51200);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    M_Teardown();
}

TEST(a_point_item_scores_less_the_lower_it_is_collected)
{
    static const uint32_t scores[] = { 52800, 52800, 87040, 130560, 171200 };
    for (int32_t difficulty = 0; difficulty < 5; difficulty++) {
        M_Setup();
        Session_SetDifficulty(difficulty);
        const VEC3 pos = M_Collect(ITEM_POINT, 202.5f);
        CHECK(pos.y > 200.0f && pos.y < 201.0f);
        CHECK_EQ_INT(g_Session->score.value, scores[difficulty]);
        CHECK_EQ_INT(g_Session->player.point_items, 1);
        CHECK_EQ_INT(g_Session->player.point_items_total, 1);
        CHECK_EQ_INT(g_Session->rank.sub, 3);
        M_Teardown();
    }
}

TEST(a_point_item_scores_the_most_above_pixel_128)
{
    M_Setup();
    Session_SetDifficulty(1);
    const VEC3 pos = M_Collect(ITEM_POINT, 130.0f);
    CHECK(pos.y > 127.0f && pos.y < 128.0f);
    CHECK_EQ_INT(g_Session->score.value, 100000);
    CHECK_EQ_INT(g_Session->rank.sub, 30);
    M_Teardown();
}

TEST(a_point_item_scores_by_the_whole_pixel)
{
    M_Setup();
    Session_SetDifficulty(1);
    const VEC3 pos = M_Collect(ITEM_POINT, 130.9f);
    CHECK(pos.y > 128.0f && pos.y < 129.0f);
    CHECK_EQ_INT(g_Session->score.value, 60000);
    CHECK_EQ_INT(g_Session->rank.sub, 3);
    M_Teardown();
}

TEST(a_bomb_item_adds_a_bomb_up_to_eight)
{
    M_Setup();
    Session_SetBombs(7);
    M_Collect(ITEM_BOMB, 300.0f);
    CHECK_EQ_INT(g_Session->player.bombs, 8);
    M_Collect(ITEM_BOMB, 300.0f);
    CHECK_EQ_INT(g_Session->player.bombs, 8);
    CHECK_EQ_INT(g_Session->rank.sub, 10);
    M_Teardown();
}

TEST(a_life_item_adds_a_life_up_to_eight)
{
    M_Setup();
    Session_SetLives(7);
    M_Collect(ITEM_LIFE, 300.0f);
    CHECK_EQ_INT(g_Session->player.lives, 8);
    CHECK_EQ_INT(g_Session->rank.value, 12);
    M_Collect(ITEM_LIFE, 300.0f);
    CHECK_EQ_INT(g_Session->player.lives, 8);
    CHECK_EQ_INT(g_Session->rank.value, 14);
    M_Teardown();
}

TEST(a_full_power_item_fills_the_power)
{
    M_Setup();
    Session_SetPower(20);
    M_Collect(ITEM_FULL_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->player.power, 128);
    CHECK_EQ_INT(g_Session->score.value, 1000);
    CHECK_EQ_INT(m_ClearCount, 1);
    CHECK_EQ_INT(fake_Gui.full_power_popup_count, 1);
    CHECK_EQ_INT(g_AsciiText->next_popup, 2);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[0], 10);
    CHECK_EQ_INT(g_AsciiText->popups[1].digit_count, 4);
    M_Collect(ITEM_FULL_POWER, 300.0f);
    CHECK_EQ_INT(g_Session->score.value, 2000);
    CHECK_EQ_INT(m_ClearCount, 1);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    M_Teardown();
}

TEST(a_star_item_scores_by_the_graze)
{
    M_Setup();
    SESSION session = *g_Session;
    session.player.graze = 100;
    Session_Restore(&session);
    M_Collect(ITEM_STAR, 300.0f);
    CHECK_EQ_INT(g_Session->score.value, 830);
    CHECK_EQ_INT(g_AsciiText->next_popup, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup2, 1);
    CHECK_EQ_INT(g_AsciiText->popups[512].digits[1], 3);
    M_Teardown();
}

TEST(a_star_item_scores_100_in_a_bomb)
{
    M_Setup();
    SESSION session = *g_Session;
    session.player.graze = 100;
    Session_Restore(&session);
    fake_Player.bombing = true;
    M_Collect(ITEM_STAR, 300.0f);
    CHECK_EQ_INT(g_Session->score.value, 100);
    M_Teardown();
}

static void M_CheckQueue(const int32_t first, const int32_t second)
{
    CHECK_EQ_INT(g_SoundEvents->queue[0], first);
    CHECK_EQ_INT(g_SoundEvents->queue[1], second);
    Sound_Reset();
}

TEST(a_collected_item_queues_the_item_sound)
{
    M_Setup();
    Session_SetPower(10);
    Sound_Reset();
    M_Collect(ITEM_POWER, 300.0f);
    M_CheckQueue(SOUND_EFFECT_ITEM, -1);
    M_Frame();
    M_CheckQueue(-1, -1);
    M_Teardown();
}

TEST(a_new_power_level_queues_the_power_up_sound)
{
    M_Setup();
    Session_SetPower(7);
    Sound_Reset();
    M_Collect(ITEM_POWER, 300.0f);
    M_CheckQueue(SOUND_EFFECT_POWER_UP, SOUND_EFFECT_ITEM);
    M_Teardown();
}

TEST(a_life_item_queues_the_extend_sound_also_at_eight_lives)
{
    M_Setup();
    Session_SetLives(7);
    Sound_Reset();
    M_Collect(ITEM_LIFE, 300.0f);
    M_CheckQueue(SOUND_EFFECT_EXTEND, SOUND_EFFECT_ITEM);
    M_Collect(ITEM_LIFE, 300.0f);
    M_CheckQueue(SOUND_EFFECT_EXTEND, SOUND_EFFECT_ITEM);
    M_Teardown();
}

TEST(a_full_power_item_queues_the_power_up_sound_below_full_power)
{
    M_Setup();
    Session_SetPower(20);
    Sound_Reset();
    M_Collect(ITEM_FULL_POWER, 300.0f);
    M_CheckQueue(SOUND_EFFECT_POWER_UP, SOUND_EFFECT_ITEM);
    M_Collect(ITEM_FULL_POWER, 300.0f);
    M_CheckQueue(SOUND_EFFECT_ITEM, -1);
    M_Teardown();
}

TEST(an_unknown_type_is_collected_without_effect)
{
    M_Setup();
    M_Collect((ITEM_TYPE)7, 300.0f);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->rank.value, 10);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    M_Teardown();
}

// Writes an ANM file whose first script draws a random sprite on each of
// its first 20 frames, which shows each step of the script as a draw from
// g_Random->
static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 64, 64);
    AnmBuilder_AddSprite(&builder, 0, 0, 0, 16, 16);
    AnmBuilder_AddSprite(&builder, 1, 16, 0, 32, 16);
    const int32_t script = AnmBuilder_BeginScript(&builder, 0);
    const uint32_t args[] = { 0, 2 };
    for (int16_t time = 0; time < 20; time++) {
        AnmBuilder_Instr(&builder, script, time, 16, args, 2);
    }
    AnmBuilder_Instr(&builder, script, 1000, 0, nullptr, 0);
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, "item.anm", bytes, size);
}

TEST(an_item_steps_its_script_until_it_is_collected)
{
    M_Setup();
    m_Directory = TestDir_Prepare("script");
    Th06Data_WriteArchives(m_Directory, -1);
    M_WriteAnm();
    CHECK(Result_Log(Th06Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "item.anm", M_FIRST_SCRIPT), LOG_LEVEL_ERROR));
    ItemPool_Spawn(
        (VEC3) { M_TOUCH_X, 300.0f, 0.0f }, ITEM_POWER, ITEM_FALLING);
    CHECK_EQ_INT(g_Random->generated, 1);
    M_Frame();
    CHECK_EQ_INT(g_Random->generated, 2);
    M_Frame();
    CHECK_EQ_INT(g_Random->generated, 3);
    fake_Player.touch_x = M_TOUCH_X;
    M_Frame();
    CHECK_EQ_INT(g_Random->generated, 3);
    M_Teardown();
    Th06Data_Unmount();
    Mem_Free(m_Directory);
}

TEST(item_drawing_keeps_positions_and_indicator_state_headlessly)
{
    M_Setup();
    Playfield_ResetArea();
    ItemPool_Spawn((VEC3) { 50.0f, -80.0f, 0.0f }, ITEM_POWER, ITEM_FALLING);
    ItemPool_Spawn((VEC3) { 70.0f, 120.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    const ITEM *const items = ItemPool_GetSlots();
    const RANDOM_STATE before = *g_Random;
    ItemPool_Draw();
    CHECK(items[0].pos.y == -80.0f);
    CHECK(items[0].vm.pos.x == 82.0f);
    CHECK(items[0].vm.pos.y == 24.0f);
    CHECK(items[0].vm.pos.z == 0.01f);
    CHECK(!items[0].on_screen);
    CHECK_EQ_INT(items[0].vm.color >> 24, 80);
    CHECK(items[1].on_screen);
    CHECK(items[1].vm.pos.x == 102.0f);
    CHECK(items[1].vm.pos.y == 136.0f);
    CHECK_EQ_INT(g_Random->seed, before.seed);
    CHECK_EQ_INT(g_Random->generated, before.generated);
    M_Teardown();
}

TEST(item_draws_identify_each_spawn)
{
    M_Setup();
    m_Directory = TestDir_Prepare("item_presentation");
    Th06Data_WriteArchives(m_Directory, -1);
    M_WriteAnm();
    CHECK(IS_OK(Th06Data_Mount(m_Directory)));
    CHECK(IS_OK(Anm_Load(0, "item.anm", M_FIRST_SCRIPT)));
    CHECK(IS_OK(Anm_CreateTexture(0, 64, 64, ANM_TEXTURE_RGBA8)));
    ItemPool_Spawn((VEC3) { 50, 100, 0 }, ITEM_POWER, ITEM_FALLING);
    ItemPool_Spawn((VEC3) { 70, 100, 0 }, ITEM_POWER, ITEM_FALLING);
    GfxRecorder_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    const uint32_t generated = g_Random->generated;
    ItemPool_Draw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_QuadId(0) != 0);
    CHECK(GfxRecorder_QuadId(0) != GfxRecorder_QuadId(1));
    CHECK_EQ_INT(g_Random->generated, generated);
    GfxRecorder_Stop();
    M_Teardown();
    Th06Data_Unmount();
    Mem_Free(m_Directory);
}
