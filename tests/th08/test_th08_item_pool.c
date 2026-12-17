#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_etama_setup.h"
#include "th08/anm.h"
#include "th08/game_time.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"

#include "core/base/memory.h"
#include "core/gfx/draw.h"
#include "core/math/x87.h"
#include "stg/random.h"

#include <string.h>

#define M_LINE 128.0f

static const VEC3 m_Pos = { 100.0f, 300.0f, 0.0f };

static void M_Setup(void)
{
    Session_Reset();
    Session_ResetScore();
    Playfield_Reset();
    Playfield_Update();
    GameTime_Resume();
    Random_Seed(99);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    fake_PlayerState.pos = (VEC3) { 192.0f, 400.0f, 0.0f };
    fake_PlayerState.shot_type.item_line = M_LINE;
    fake_PlayerState.shot_type.item_collect_size = 16.0f;
    fake_PlayerState.shot_type.item_pull_speed = 8.0f;
    fake_PlayerState.shot_type.item_speed = 1.0f;
    fake_PlayerState.shot_type_focused.item_speed = 1.0f;
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    EtamaSetup_Install();
    ItemPool_Reset();
}

static void M_Teardown(void)
{
    Anm_Shutdown();
    GfxRecorder_Stop();
}

static int32_t M_CountActive(void)
{
    int32_t count = 0;
    for (const ITEM *item = g_ItemPool->first; item != nullptr;
         item = item->next) {
        count++;
    }
    return count;
}

TEST(drops_join_the_active_items_in_the_order_they_drop)
{
    M_Setup();
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_BOMB, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_STAR, ITEM_HOMING);
    const ITEM *const first = g_ItemPool->first;
    CHECK(first == &g_ItemPool->slots[0]);
    CHECK_EQ_INT(first->type, ITEM_POINT);
    CHECK_EQ_INT(first->next->type, ITEM_BOMB);
    CHECK_EQ_INT(first->next->next->type, ITEM_STAR);
    CHECK_EQ_INT(first->next->next->state, ITEM_HOMING);
    CHECK(g_ItemPool->last == first->next->next);
    CHECK_EQ_INT(g_ItemPool->next_slot, 3);
    CHECK(first->vm.script == Anm_GetScript(EFFECT_FIRST_SCRIPT + 0x3e));
    M_Teardown();
}

TEST(items_draw_clipped_to_the_play_area)
{
    M_Setup();
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    Gfx_BeginTick((GFX_COLOR) {});
    ItemPool_Draw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_PASS_VIEW *const view = &GfxRecorder_Quad(0)->view;
    CHECK(view->scissor_x == 32.0f && view->scissor_y == 16.0f);
    CHECK(view->scissor_width == 384.0f && view->scissor_height == 448.0f);
    M_Teardown();
}

TEST(a_drop_outside_x_minus_64_to_448_drops_nothing)
{
    M_Setup();
    ItemPool_Spawn((VEC3) { -64.5f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn((VEC3) { 448.5f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    CHECK_EQ_INT(M_CountActive(), 0);
    ItemPool_Spawn((VEC3) { 448.0f, 0.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    CHECK_EQ_INT(M_CountActive(), 1);
    M_Teardown();
}

TEST(power_items_drop_as_power_points_at_full_power)
{
    M_Setup();
    Session_SetPower(128.0f);
    ItemPool_Spawn(m_Pos, ITEM_POWER, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_BIG_POWER, ITEM_FALLING);
    CHECK_EQ_INT(g_ItemPool->first->type, ITEM_POWER_POINT);
    CHECK_EQ_INT(g_ItemPool->last->type, ITEM_POWER_POINT);
    M_Teardown();
}

TEST(time_orbs_rise_and_graze_time_orbs_burst)
{
    M_Setup();
    ItemPool_Spawn(m_Pos, ITEM_TIME_ORB, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_GRAZE_TIME_ORB, ITEM_HOMING);
    const ITEM *const orb = g_ItemPool->first;
    CHECK_EQ_INT(orb->state, ITEM_RISING);
    CHECK(orb->velocity.y <= -2.0f && orb->velocity.y >= -2.2f);
    CHECK(orb->velocity.x >= -0.6f && orb->velocity.x <= 0.6f);
    CHECK_EQ_INT(orb->next->type, ITEM_TIME_ORB);
    CHECK_EQ_INT(orb->next->state, ITEM_BURST);
    M_Teardown();
}

TEST(time_orbs_drop_falling_while_the_player_dies)
{
    M_Setup();
    fake_PlayerState.state.value = PLAYER_DYING;
    ItemPool_Spawn(m_Pos, ITEM_TIME_ORB, ITEM_FALLING);
    CHECK_EQ_INT(g_ItemPool->first->state, ITEM_FALLING);
    CHECK(g_ItemPool->first->velocity.y == -0.9f);
    M_Teardown();
}

TEST(a_falling_item_below_the_play_area_is_freed)
{
    M_Setup();
    ItemPool_Spawn((VEC3) { 100.0f, 470.0f, 0.0f }, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    CHECK(!ItemPool_Update().clear_bullets);
    CHECK_EQ_INT(M_CountActive(), 1);
    CHECK(!g_ItemPool->slots[0].active);
    CHECK(g_ItemPool->first == &g_ItemPool->slots[1]);
    M_Teardown();
}

// Spawns a falling point item and returns its state after one update.
static int8_t M_StateAfterUpdate(void)
{
    ItemPool_Reset();
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    ItemPool_Update();
    return g_ItemPool->first->state;
}

TEST(above_the_item_line_items_fly_in_focused_at_full_power_or_for_marisa)
{
    M_Setup();
    CHECK_EQ_INT(M_StateAfterUpdate(), ITEM_FALLING);
    fake_PlayerState.pos.y = M_LINE - 1.0f;
    CHECK_EQ_INT(M_StateAfterUpdate(), ITEM_FALLING);
    fake_PlayerState.move.focused = 1;
    CHECK_EQ_INT(M_StateAfterUpdate(), ITEM_HOMING);
    fake_PlayerState.move.focused = 0;
    Session_SetPower(128.0f);
    CHECK_EQ_INT(M_StateAfterUpdate(), ITEM_HOMING);
    Session_SetPower(0.0f);
    Session_SetCharacter(SHOT_TYPE_MARISA);
    CHECK_EQ_INT(M_StateAfterUpdate(), ITEM_HOMING);
    Session_SetCharacter(SHOT_TYPE_REIMU);
    CHECK_EQ_INT(M_StateAfterUpdate(), ITEM_FALLING);
    M_Teardown();
}

TEST(a_dying_player_lets_homing_items_fall)
{
    M_Setup();
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_HOMING);
    fake_PlayerState.state.value = PLAYER_DYING;
    ItemPool_Update();
    CHECK_EQ_INT(g_ItemPool->first->state, ITEM_FALLING);
    M_Teardown();
}

TEST(a_rising_time_orb_homes_once_it_stops_rising)
{
    M_Setup();
    ItemPool_Spawn(m_Pos, ITEM_TIME_ORB, ITEM_FALLING);
    const ITEM *const orb = g_ItemPool->first;
    int32_t frames = 0;
    while (orb->state == ITEM_RISING && frames < 100) {
        ItemPool_Update();
        frames++;
    }
    CHECK_EQ_INT(orb->state, ITEM_HOMING);
    CHECK(frames >= 25 && frames <= 28);
    M_Teardown();
}

TEST(a_bursting_time_orb_is_collected_only_once_it_stops_rising)
{
    M_Setup();
    fake_Player.collects = true;
    ItemPool_Spawn(m_Pos, ITEM_GRAZE_TIME_ORB, ITEM_FALLING);
    ItemPool_Update();
    CHECK_EQ_INT(M_CountActive(), 1);
    CHECK_EQ_INT(g_Session->night.time_orbs, 0);
    for (int32_t i = 0; i < 60 && M_CountActive() != 0; i++) {
        ItemPool_Update();
    }
    CHECK_EQ_INT(M_CountActive(), 0);
    CHECK_EQ_INT(g_Session->night.time_orbs, 1);
    CHECK_EQ_INT(fake_SpellCard.bonus_added, 8000);
    M_Teardown();
}

TEST(filling_the_power_asks_for_a_clear_and_goes_on_after_it)
{
    M_Setup();
    Session_SetPower(127.0f);
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_POWER, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_BIG_POWER, ITEM_FALLING);
    fake_Player.collects = true;
    CHECK(ItemPool_Update().clear_bullets);
    CHECK(g_ItemPool->first == &g_ItemPool->slots[1]);
    CHECK(g_ItemPool->slots[1].active);
    CHECK(g_ItemPool->slots[2].active);
    CHECK_EQ_INT(g_ItemPool->slots[3].type, ITEM_POWER_POINT);
    CHECK_EQ_INT(fake_Gui.full_power_popup_count, 1);
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    ItemPool_Spawn(m_Pos, ITEM_STAR, ITEM_HOMING);
    CHECK(!ItemPool_Update().clear_bullets);
    CHECK_EQ_INT(M_CountActive(), 0);
    CHECK_EQ_INT(X87_Ftol(g_Session->player.power), 128);
    M_Teardown();
}

TEST(a_spell_card_keeps_the_bullets_as_the_power_fills)
{
    M_Setup();
    fake_SpellCard.state.active = true;
    Session_SetPower(127.0f);
    ItemPool_Spawn(m_Pos, ITEM_POWER, ITEM_FALLING);
    fake_Player.collects = true;
    CHECK(!ItemPool_Update().clear_bullets);
    ItemPool_Spawn(m_Pos, ITEM_FULL_POWER, ITEM_FALLING);
    Session_SetPower(100.0f);
    CHECK(ItemPool_Update().clear_bullets);
    M_Teardown();
}

TEST(collecting_a_time_orb_moves_the_gauge_by_the_focus)
{
    M_Setup();
    Session_SetUpGauge();
    const int16_t gauge = g_Session->gauge.value;
    fake_Player.collects = true;
    fake_PlayerState.move.focused = 1;
    ItemPool_Spawn(m_Pos, ITEM_TIME_ORB, ITEM_FALLING);
    fake_PlayerState.shots.fire_timer.current = -1;
    ItemPool_Update();
    CHECK_EQ_INT(g_Session->night.time_orbs, 1);
    CHECK(g_Session->gauge.value >= gauge);
    M_Teardown();
}

TEST(a_held_gauge_ignores_time_orbs_until_the_hold_ends)
{
    M_Setup();
    Session_SetUpGauge();
    const int16_t gauge = g_Session->gauge.value;
    fake_Player.collects = true;
    fake_PlayerState.move.focused = 1;
    fake_PlayerState.shots.fire_timer.current = -1;
    ItemPool_HoldGauge(1);
    ItemPool_Spawn(m_Pos, ITEM_TIME_ORB, ITEM_FALLING);
    ItemPool_Update();
    CHECK_EQ_INT(g_Session->night.time_orbs, 1);
    CHECK_EQ_INT(g_Session->gauge.value, gauge);
    ItemPool_Spawn(m_Pos, ITEM_TIME_ORB, ITEM_FALLING);
    ItemPool_Update();
    CHECK_EQ_INT(g_Session->night.time_orbs, 2);
    CHECK_EQ_INT(g_Session->gauge.value, gauge + 111);
    M_Teardown();
}

TEST(collect_all_and_recycle_set_every_item_flying_and_falling)
{
    M_Setup();
    ItemPool_Spawn(m_Pos, ITEM_POINT, ITEM_FALLING);
    ItemPool_Spawn(m_Pos, ITEM_POWER, ITEM_FALLING);
    ItemPool_CollectAll();
    CHECK_EQ_INT(g_ItemPool->first->state, ITEM_HOMING);
    CHECK(g_ItemPool->last->velocity.y == -0.5f);
    ItemPool_RecycleCollected();
    CHECK_EQ_INT(g_ItemPool->first->state, ITEM_FALLING);
    CHECK(g_ItemPool->last->velocity.y == -0.9f);
    M_Teardown();
}
