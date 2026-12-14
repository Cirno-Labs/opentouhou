#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <math.h>

static char *m_Directory;

// The sides in the order that their strategies were asked, this run.
static SIDE_ID m_Controlled[4];
static int32_t m_ControlCount;

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static void M_Start(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static PLAYER_INPUT M_Control(const SIDE_ID side)
{
    if (m_ControlCount < 4) {
        m_Controlled[m_ControlCount] = side;
    }
    m_ControlCount++;
    return (PLAYER_INPUT) {};
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};

// Writes Reimu's sprites: one sprite and no scripts.
static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Registers both sides as Reimu, with the test sprites and shot type.
static void M_Setup(const char *const case_name)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Session_StartStage(true);
    m_Directory = TestDir_Prepare(case_name);
    Th09Data_WriteSht(m_Directory, "pl00.sht");
    M_WriteAnm("pl00.anm");
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    m_ControlCount = 0;
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
        CHECK(Result_Log(Player_Register(side, &m_Idle), LOG_LEVEL_ERROR));
    }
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

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
}

TEST(registering_chains_the_sides_in_side_order)
{
    M_Setup("register");
    const CHAIN_ELEM *const calc = ChainProbe_GetCalc()->next;
    CHECK_EQ_INT(calc->priority, 0xf);
    CHECK_EQ_INT(calc->next->priority, 0x10);
    CHECK(calc->next->next == nullptr);
    const CHAIN_ELEM *draw = ChainProbe_GetDraw()->next;
    const int16_t draws[] = { 0xc, 0xd, 0xe, 0xf };
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(draw->priority, draws[i]);
        draw = draw->next;
    }
    CHECK(draw == nullptr);
    Player_Enter(SIDE_P2);
    Player_Enter(SIDE_P1);
    M_Run(1);
    CHECK_EQ_INT(m_ControlCount, 2);
    CHECK_EQ_INT(m_Controlled[0], SIDE_P1);
    CHECK_EQ_INT(m_Controlled[1], SIDE_P2);
    M_Teardown();
}

TEST(a_new_player_waits_below_the_play_area_until_it_enters)
{
    M_Setup("waits");
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const PLAYER *const player = &g_Players[side];
        CHECK_EQ_INT(player->state.value, PLAYER_WAITING);
        CHECK(player->pos.x == -160.0f);
        CHECK(player->box.hitbox_size.x == TH09_DATA_SHT_HITBOX / 2.0f);
        CHECK(player->box.graze_size.y == TH09_DATA_SHT_GRAZE / 2.0f);
        CHECK(player->shots.gauge == PLAYER_GAUGE_LEVEL);
    }
    M_Run(3);
    CHECK_EQ_INT(m_ControlCount, 0);
    Player_Enter(SIDE_P1);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.value, PLAYER_RESPAWNING);
    CHECK_EQ_INT(g_Players[SIDE_P2].state.value, PLAYER_WAITING);
    M_Teardown();
}

TEST(a_clear_circle_takes_the_bullets_inside_it_after_its_delay)
{
    M_Setup("clear");
    Player_Enter(SIDE_P1);
    const VEC3 at = { 10.0f, 100.0f, 0.0f };
    const PLAYER_AREA *const area = Player_AddAreaCircle(
        SIDE_P1, PLAYER_AREA_CLEAR, at, 16.0f, 0.0f, 0, 3, 1);
    const VEC3 inside = { 20.0f, 100.0f, 0.0f };
    const VEC3 outside = { 30.0f, 100.0f, 0.0f };
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, inside, nullptr), PLAYER_CONTACT_NONE);
    M_Run(1);
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, inside, nullptr), PLAYER_CONTACT_CLEARED);
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, outside, nullptr), PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P2, inside, nullptr), PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(area->hits, 1);
    M_Run(3);
    CHECK(!area->active);
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, inside, nullptr), PLAYER_CONTACT_NONE);
    M_Teardown();
}

TEST(a_box_area_reaches_half_its_size_each_way)
{
    M_Setup("box");
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    Player_AddArea(SIDE_P2, PLAYER_AREA_CLEAR, at, 20.0f, 10.0f, 0, 5, 0);
    const VEC3 edge = { 10.0f, 5.0f, 0.0f };
    const VEC3 past = { 10.5f, 0.0f, 0.0f };
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P2, edge, nullptr), PLAYER_CONTACT_CLEARED);
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P2, past, nullptr), PLAYER_CONTACT_NONE);
    M_Teardown();
}

TEST(a_tilted_box_turns_the_bullet_back_by_its_angle)
{
    M_Setup("tilted");
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    // Turned back by 0.7, the point sits at 6.9844546, -3.66 from the
    // centre: x only when cos * 7.7 rounds once, as fcos left on the stack.
    const VEC3 pos = { 7.7f, 1.7f, 0.0f };
    PLAYER_AREA *const area = Player_AddArea(
        SIDE_P1, PLAYER_AREA_CLEAR, at, 13.968909f, 8.0f, 0, 5, 0);
    area->angle = 0.7f;
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, pos, nullptr), PLAYER_CONTACT_CLEARED);
    area->width = nextafterf(area->width, 0.0f);
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, pos, nullptr), PLAYER_CONTACT_NONE);
    // Turned the other way, the point leaves the box's height.
    area->width = 10.0f;
    const VEC3 mirrored = { 7.7f, -1.7f, 0.0f };
    CHECK_EQ_INT(
        Player_CheckHitAreas(SIDE_P1, mirrored, nullptr), PLAYER_CONTACT_NONE);
    M_Teardown();
}

TEST(a_full_area_pool_hands_out_the_spare_again)
{
    M_Setup("spare");
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    PLAYER_AREA *last = nullptr;
    for (int32_t i = 0; i < PLAYER_AREA_COUNT - 1; i++) {
        last = Player_AddArea(
            SIDE_P1, PLAYER_AREA_DAMAGE, at, 1.0f, 1.0f, 0, 9, 0);
    }
    const PLAYER *const player = &g_Players[SIDE_P1];
    CHECK_EQ_INT(player->areas.active_count, PLAYER_AREA_COUNT - 1);
    CHECK(last != &player->areas.items[PLAYER_AREA_COUNT]);
    const PLAYER_AREA *const spare =
        Player_AddArea(SIDE_P1, PLAYER_AREA_DAMAGE, at, 1.0f, 1.0f, 0, 9, 0);
    CHECK(spare == &player->areas.items[PLAYER_AREA_COUNT]);
    CHECK(
        Player_AddArea(SIDE_P1, PLAYER_AREA_DAMAGE, at, 1.0f, 1.0f, 0, 9, 0)
        == spare);
    M_Teardown();
}

TEST(a_waiting_spare_leaves_the_end_of_the_list_alone)
{
    M_Setup("spare-wait");
    Player_Enter(SIDE_P1);
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    const PLAYER *const player = &g_Players[SIDE_P1];
    const PLAYER_AREA *const spare = &player->areas.items[PLAYER_AREA_COUNT];
    PLAYER_AREA *area = nullptr;
    while (area != spare) {
        area = Player_AddArea(
            SIDE_P1, PLAYER_AREA_DAMAGE, at, 1.0f, 1.0f, 0, 9, 2);
    }
    const int32_t end = player->areas.active_count;
    CHECK(player->areas.active[end] == nullptr);
    M_Run(2);
    CHECK(player->areas.active[end] == nullptr);
    M_Run(1);
    CHECK(player->areas.active[end] == spare);
    M_Teardown();
}

TEST(damage_areas_deal_their_damage_up_to_their_most)
{
    M_Setup("damage");
    Player_Enter(SIDE_P1);
    M_Run(1);
    const VEC3 at = { 0.0f, 50.0f, 0.0f };
    PLAYER_AREA *const area = Player_AddAreaCircle(
        SIDE_P1, PLAYER_AREA_SPELL, at, 8.0f, 0.0f, 4, 9, 0);
    area->max_damage = 6;
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    int32_t bullets = -1;
    int32_t spell = 0;
    CHECK_EQ_INT(Player_CalcDamage(SIDE_P1, at, size, &bullets, &spell), 4);
    CHECK_EQ_INT(bullets, 0);
    CHECK_EQ_INT(spell, 4);
    CHECK_EQ_INT(Player_CalcDamage(SIDE_P1, at, size, &bullets, &spell), 2);
    CHECK_EQ_INT(spell, 4);
    CHECK_EQ_INT(area->damage, 0);
    M_Teardown();
}

TEST(the_gauge_stays_within_1_and_400)
{
    M_Setup("gauge");
    Player_AddGauge(SIDE_P1, 1000.0f);
    CHECK(g_Players[SIDE_P1].shots.gauge == PLAYER_GAUGE_MAX);
    Player_SubGauge(SIDE_P1, 399.5f);
    CHECK(g_Players[SIDE_P1].shots.gauge == 1.0f);
    Player_AddGauge(SIDE_P2, 50.0f);
    CHECK(g_Players[SIDE_P2].shots.gauge == 150.0f);
    Session_SetCharacter(SIDE_P2, CHARACTER_MARISA);
    Player_AddGauge(SIDE_P2, 100.0f);
    CHECK(g_Players[SIDE_P2].shots.gauge == 265.0f);
    M_Teardown();
}

TEST(a_combo_rounds_its_value_up_and_runs_out)
{
    M_Setup("combo");
    Player_Enter(SIDE_P1);
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    Player_AddCombo(SIDE_P1, at, 0, 0, 0, 15);
    const PLAYER_COMBO *const combo = &g_Players[SIDE_P1].combo;
    CHECK_EQ_INT(combo->count, 1);
    CHECK_EQ_INT(combo->value, 20);
    CHECK_EQ_INT(combo->bonus, 20);
    CHECK_EQ_INT(combo->timer.current, 30);
    Player_AddCombo(SIDE_P1, at, 0, 0, 0, 10);
    CHECK_EQ_INT(combo->count, 2);
    CHECK_EQ_INT(combo->max_count, 2);
    CHECK_EQ_INT(combo->value, 30);
    CHECK_EQ_INT(combo->timer.current, 35);
    M_Run(35);
    CHECK_EQ_INT(combo->count, 0);
    CHECK_EQ_INT(combo->value, 30);
    M_Run(45);
    CHECK_EQ_INT(combo->value, 0);
    CHECK_EQ_INT(combo->bonus, 0);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].score.value, 3);
    M_Teardown();
}

// The tag that PLAYER_EVENT_STRUCK passed last.
static void *m_Struck;

static void M_OnStruck([[maybe_unused]] void *const arg, void *const data)
{
    m_Struck = data;
}

TEST(a_threat_on_the_hitbox_strikes_its_tag_and_kills_the_player)
{
    M_Setup("threat");
    Session_SetLives(SIDE_P1, 5);
    Player_Reset(SIDE_P1);
    Player_Enter(SIDE_P1);
    const PLAYER *const player = &g_Players[SIDE_P1];
    for (int32_t i = 0; i < 100 && player->state.value != PLAYER_ALIVE; i++) {
        M_Run(1);
    }
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    m_Struck = nullptr;
    CHECK(Result_Log(
        Hook_Subscribe(PLAYER_EVENT_STRUCK, M_OnStruck, nullptr),
        LOG_LEVEL_ERROR));
    static int32_t tag;
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    const VEC3 away = Vec3_Add(player->pos, (VEC3) { 40.0f, 0.0f, 0.0f });
    Player_AddThreat(SIDE_P1, away, size, &tag);
    M_Run(1);
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    CHECK_EQ_INT(player->threats.count, 0);
    CHECK(m_Struck == nullptr);
    Player_AddThreat(SIDE_P1, away, size, nullptr);
    Player_AddThreat(SIDE_P1, player->pos, size, &tag);
    M_Run(1);
    CHECK_EQ_INT(player->state.value, PLAYER_DYING);
    // A death takes the rank's tier, 2 as the stage starts.
    CHECK_EQ_INT(player->state.lives, 3);
    CHECK(m_Struck == &tag);
    Hook_Unsubscribe(PLAYER_EVENT_STRUCK, M_OnStruck, nullptr);
    M_Teardown();
}

TEST(a_threat_circle_kills_the_player_once_it_reaches_the_hitbox)
{
    M_Setup("threat_circle");
    Session_SetLives(SIDE_P1, 5);
    Player_Reset(SIDE_P1);
    Player_Enter(SIDE_P1);
    const PLAYER *const player = &g_Players[SIDE_P1];
    for (int32_t i = 0; i < 100 && player->state.value != PLAYER_ALIVE; i++) {
        M_Run(1);
    }
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    const VEC3 away = Vec3_Add(player->pos, (VEC3) { 40.0f, 0.0f, 0.0f });
    Player_AddThreatCircle(SIDE_P1, away, 30.0f);
    M_Run(1);
    CHECK_EQ_INT(player->state.value, PLAYER_ALIVE);
    CHECK_EQ_INT(player->threats.count, 0);
    Player_AddThreatCircle(SIDE_P1, away, 45.0f);
    M_Run(1);
    CHECK_EQ_INT(player->state.value, PLAYER_DYING);
    // The blow-back takes fcos and fsin of its random angle.
    CHECK(player->move.delta.x == X87_Cos(player->move.angle));
    CHECK(player->move.delta.y == X87_Sin(player->move.angle));
    M_Teardown();
}

TEST(slowing_a_frame_scales_the_movement_until_the_next_update)
{
    M_Setup("slow_frame");
    Session_SetLives(SIDE_P1, 5);
    Player_Reset(SIDE_P1);
    Player_Enter(SIDE_P1);
    const PLAYER *const player = &g_Players[SIDE_P1];
    for (int32_t i = 0; i < 100 && player->state.value != PLAYER_ALIVE; i++) {
        M_Run(1);
    }
    Player_SlowFrame(SIDE_P1, 0.5f);
    Player_SlowFrame(SIDE_P1, 0.4f);
    CHECK(player->move.frame_scale_x == 0.2f);
    CHECK(player->move.frame_scale_y == 0.2f);
    CHECK(g_Players[SIDE_P2].move.frame_scale_x == 1.0f);
    M_Run(1);
    CHECK(player->move.frame_scale_x == 1.0f);
    CHECK(player->move.frame_scale_y == 1.0f);
    M_Teardown();
}

TEST(a_sent_attack_raises_the_shot_or_the_base_level_up_to_16)
{
    M_Setup("raise_levels");
    const int32_t other = g_Players[SIDE_P2].state.base_level;
    Player_SetLevel(SIDE_P1, 15);
    Player_RaiseShotLevel(SIDE_P1);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.level, 16);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.base_level, 15);
    Player_RaiseShotLevel(SIDE_P1);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.level, 16);
    Player_RaiseBaseLevel(SIDE_P1);
    Player_RaiseBaseLevel(SIDE_P1);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.base_level, 16);
    CHECK_EQ_INT(g_Players[SIDE_P2].state.base_level, other);
    M_Teardown();
}

TEST(bullets_turn_to_their_angle_when_their_sprite_auto_rotates)
{
    M_Setup("auto_rotate");
    Player_Enter(SIDE_P1);
    PLAYER *const player = (PLAYER *)&g_Players[SIDE_P1];
    const SHOT shot = {};
    for (int32_t i = 0; i < 2; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        Anm_ResetVm(&bullet->vm);
        Anm_SetSprite(&bullet->vm, PLAYER_FIRST_SPRITE(SIDE_P1));
        bullet->vm.auto_rotate = 1;
        bullet->vm.draw_mode = ANM_DRAW_MODE_UNROTATED;
        bullet->pos = (VEC3) { 100.0f, 100.0f, 0.495f };
        bullet->angle = 1.0f;
        bullet->shot = &shot;
        bullet->state = i == 0 ? PLAYER_BULLET_FLYING : PLAYER_BULLET_HIT;
    }
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK(player->bullets[0].vm.rotation.z == 1.0f);
    CHECK(player->bullets[1].vm.rotation.z == 1.0f);
    CHECK(player->bullets[0].vm.pos.z == 0.4f);
    CHECK(player->bullets[1].vm.pos.z == 0.2f);
    // A flying bullet draws first and turned; a hit one draws last and by
    // its draw mode, here unrotated.
    const int32_t count = GfxRecorder_QuadCount();
    CHECK(count >= 2);
    const GFX_VERTEX *const flying = GfxRecorder_Quad(0)->vertices;
    const GFX_VERTEX *const hit = GfxRecorder_Quad(count - 1)->vertices;
    CHECK(flying[0].position.y != flying[1].position.y);
    CHECK(hit[0].position.y == hit[1].position.y);
    M_Teardown();
}
