#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

static char *m_Directory;
static EFFECT m_Focus;

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static PLAYER_INPUT M_Control([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) {};
}

static void M_Start(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};

// Sets the players' state that only the enemies and the focus set.
static PLAYER *M_Player(const SIDE_ID side)
{
    return (PLAYER *)&g_Players[side];
}

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Registers P1 as Reimu, with the test sprites and shot type, with no orb
// target and with m_Focus as its focus area.
static void M_Setup(const char *const case_name)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    m_Directory = TestDir_Prepare(case_name);
    Th09Data_WriteSht(m_Directory, "pl00.sht");
    M_WriteAnm("pl00.anm");
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Session_SetCharacter(SIDE_P1, CHARACTER_REIMU);
    CHECK(Result_Log(Player_Register(SIDE_P1, &m_Idle), LOG_LEVEL_ERROR));
    M_Player(SIDE_P1)->orb_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    memset(&m_Focus, 0, sizeof(m_Focus));
    M_Player(SIDE_P1)->effects.focus_character = &m_Focus;
}

static void M_Teardown(void)
{
    M_Player(SIDE_P1)->effects.focus_character = nullptr;
    Player_Remove(SIDE_P1);
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Returns a flying bullet at pos with velocity, whose timer just ticked to
// frame.
static PLAYER_BULLET M_Bullet(
    const VEC3 pos, const VEC3 velocity, const int32_t frame)
{
    PLAYER_BULLET bullet = {
        .pos = pos,
        .velocity = velocity,
        .speed = sqrtf(velocity.x * velocity.x + velocity.y * velocity.y),
        .state = PLAYER_BULLET_FLYING,
    };
    Timer_Set(&bullet.timer, frame - 1);
    Timer_Tick(&bullet.timer);
    return bullet;
}

static bool M_Near(const float a, const float b)
{
    return fabsf(a - b) < 0.0001f;
}

// Returns pos offset by x and y from P1.
static VEC3 M_FromPlayer(const float x, const float y)
{
    const VEC3 at = g_Players[SIDE_P1].pos;
    return (VEC3) { at.x + x, at.y + y, 0.0f };
}

TEST(gathering_puts_each_characters_shot_callbacks_at_their_index)
{
    SHOT_CALLBACKS callbacks = {};
    Player_GatherShotCallbacks(&callbacks);
    CHECK(callbacks.update[1] == g_PlayerCharacterReimu.shots.update[1]);
    CHECK(callbacks.fire[0] == nullptr);
    CHECK(callbacks.update[0] == nullptr);
}

// Reimu

TEST(reimus_orbs_speed_up_by_a_third_without_a_target_from_frame_40)
{
    M_Setup("reimu_speed");
    const SHOT_UPDATE update = g_PlayerCharacterReimu.shots.update[1];
    const VEC3 up = { 0.0f, -4.0f, 0.0f };
    PLAYER_BULLET early = M_Bullet((VEC3) {}, up, 39);
    CHECK(!update(SIDE_P1, &early));
    CHECK(early.speed == 4.0f);
    PLAYER_BULLET bullet = M_Bullet((VEC3) {}, up, 40);
    CHECK(!update(SIDE_P1, &bullet));
    CHECK(M_Near(bullet.speed, 4.3333335f));
    CHECK(M_Near(bullet.velocity.y, -4.3333335f));
    CHECK(M_Near(bullet.angle, -MATH_HALF_PI));
    M_Teardown();
}

TEST(reimus_orbs_steer_to_the_orb_target)
{
    M_Setup("reimu_steer");
    M_Player(SIDE_P1)->orb_target = (VEC3) { 100.0f, 0.0f, 0.0f };
    const VEC3 up = { 0.0f, -4.0f, 0.0f };
    PLAYER_BULLET bullet = M_Bullet((VEC3) {}, up, 40);
    g_PlayerCharacterReimu.shots.update[1](SIDE_P1, &bullet);
    CHECK(M_Near(bullet.velocity.x, 1.0f));
    CHECK(M_Near(bullet.velocity.y, -4.0f));
    CHECK(M_Near(bullet.speed, sqrtf(17.0f)));
    M_Teardown();
}

TEST(reimus_focus_circle_holds_what_is_inside_its_radius)
{
    M_Setup("reimu_focus");
    m_Focus.radius = 32.0f;
    CHECK(g_PlayerCharacterReimu.is_near(SIDE_P1, M_FromPlayer(31.0f, 0.0f)));
    CHECK(!g_PlayerCharacterReimu.is_near(SIDE_P1, M_FromPlayer(0.0f, 33.0f)));
    M_Teardown();
}

TEST(reimus_combo_spends_its_cost_per_attack)
{
    M_Setup("reimu_combo");
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    PLAYER_COMBO combo = { .extra_points = cost * 2 + 3 };
    g_PlayerCharacterReimu.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 3);
    M_Teardown();
}

// Marisa

TEST(marisas_focus_area_opens_above_the_player)
{
    M_Setup("marisa_focus");
    const PLAYER_CHARACTER *const marisa = &g_PlayerCharacterMarisa;
    // 100 above, the width is (448 * 448 - 316 * 316) * 0.05 * 0.05.
    m_Focus.spread = 0.05f;
    CHECK(marisa->is_near(SIDE_P1, M_FromPlayer(15.0f, -100.0f)));
    CHECK(!marisa->is_near(SIDE_P1, M_FromPlayer(16.0f, -100.0f)));
    CHECK(!marisa->is_near(SIDE_P1, M_FromPlayer(0.0f, 32.0f)));
    m_Focus.spread = 0.0f;
    CHECK(marisa->is_near(SIDE_P1, M_FromPlayer(14.0f, -100.0f)));
    CHECK(!marisa->is_near(SIDE_P1, M_FromPlayer(14.5f, -100.0f)));
    M_Teardown();
}

TEST(marisas_combo_spends_less_than_it_needs)
{
    M_Setup("marisa_combo");
    const int32_t rank = g_Session->rank.value;
    PLAYER_COMBO combo = { .extra_points = (40 - rank) * 3 };
    g_PlayerCharacterMarisa.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, (40 - rank) * 3 - (30 - rank) * 4);
    M_Teardown();
}

// Sakuya

TEST(sakuyas_laser_fires_on_its_frame_with_an_empty_trail)
{
    M_Setup("sakuya_laser");
    const SHOT_FIRE fire = g_PlayerCharacterSakuya.shots.fire[1];
    const SHOT shot = { .frame = 3, .offset_x = 12.0f, .sound = -1 };
    PLAYER_BULLET bullet = {};
    CHECK(!fire(SIDE_P1, &bullet, 2, &shot));
    CHECK(fire(SIDE_P1, &bullet, 3, &shot));
    CHECK_EQ_INT(bullet.type, 2);
    CHECK_EQ_INT(bullet.trail_length, 15);
    CHECK(bullet.velocity.z == 12.0f);
    CHECK(bullet.pos.x == -999.0f);
    CHECK(bullet.trail[0].x == -999.0f);
    CHECK(bullet.trail[PLAYER_TRAIL_COUNT - 1].x == -999.0f);
    M_Teardown();
}

TEST(sakuyas_laser_follows_the_player_and_trails_spell_boxes_for_30_frames)
{
    M_Setup("sakuya_trail");
    const PLAYER_CHARACTER *const sakuya = &g_PlayerCharacterSakuya;
    const SHOT shot = { .offset_x = 12.0f, .sound = -1 };
    PLAYER_BULLET bullet = {};
    CHECK(sakuya->shots.fire[1](SIDE_P1, &bullet, 0, &shot));
    const PLAYER *const player = &g_Players[SIDE_P1];
    const int32_t areas = player->areas.active_count;
    CHECK(!sakuya->shots.update[2](SIDE_P1, &bullet));
    CHECK(bullet.pos.x == player->pos.x + 12.0f);
    CHECK(bullet.pos.y == player->pos.y * 0.5f);
    CHECK(bullet.size.y == player->pos.y);
    CHECK(bullet.trail[0].x == bullet.pos.x);
    CHECK_EQ_INT(player->areas.active_count, areas);
    CHECK(!sakuya->shots.update[2](SIDE_P1, &bullet));
    CHECK(bullet.trail[1].y == bullet.pos.y - 1.0f);
    CHECK_EQ_INT(player->areas.active_count, areas + 1);
    CHECK_EQ_INT(player->areas.active[areas]->kind, (int32_t)PLAYER_AREA_SPELL);
    for (int32_t i = 2; i < 30; i++) {
        CHECK(!sakuya->shots.update[2](SIDE_P1, &bullet));
    }
    CHECK(sakuya->shots.update[2](SIDE_P1, &bullet));
    CHECK_EQ_INT(bullet.state, PLAYER_BULLET_FREE);
    M_Teardown();
}

TEST(a_shot_takes_its_velocity_from_unrounded_cos_and_sin)
{
    M_Setup("fire_shot");
    const SHOT shot = { .angle = 0.5f, .speed = 7.7f, .sound = -1 };
    PLAYER_BULLET bullet = {};
    Player_FireShot(SIDE_P1, &bullet, &shot);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(0.5f, 7.7f, &x, &y);
    CHECK(bullet.velocity.x == x && bullet.velocity.y == y);
    // Rounding cos to a float first gives another last bit here.
    CHECK(bullet.velocity.x != X87_Cos(0.5f) * 7.7f);
    M_Teardown();
}

TEST(sakuyas_knives_stand_still_then_turn_to_the_target_on_frame_30)
{
    M_Setup("sakuya_knife");
    const PLAYER_CHARACTER *const sakuya = &g_PlayerCharacterSakuya;
    const SHOT shot = { .angle = 0.5f, .speed = 5.0f, .sound = -1 };
    PLAYER_BULLET bullet = {};
    CHECK(sakuya->shots.fire[2](SIDE_P1, &bullet, 0, &shot));
    CHECK(bullet.velocity.x == 0.0f && bullet.velocity.y == 0.0f);
    CHECK(bullet.angle == 0.5f);
    bullet = M_Bullet((VEC3) {}, (VEC3) {}, 29);
    bullet.speed = 5.0f;
    const SHOT_UPDATE update = sakuya->shots.update[3];
    update(SIDE_P1, &bullet);
    CHECK(bullet.velocity.x == 0.0f && bullet.velocity.y == 0.0f);
    bullet = M_Bullet((VEC3) {}, (VEC3) {}, 30);
    bullet.speed = 5.0f;
    update(SIDE_P1, &bullet);
    CHECK(M_Near(bullet.angle, -MATH_HALF_PI));
    CHECK(M_Near(bullet.velocity.y, -5.0f));
    M_Player(SIDE_P1)->orb_target = (VEC3) { 0.0f, 100.0f, 0.0f };
    bullet = M_Bullet((VEC3) {}, (VEC3) {}, 30);
    bullet.speed = 5.0f;
    update(SIDE_P1, &bullet);
    CHECK(M_Near(bullet.angle, MATH_HALF_PI));
    CHECK(M_Near(bullet.velocity.y, 5.0f));
    // fsincos leaves cos and sin unrounded for the multiply by the speed.
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(bullet.angle, 5.0f, &x, &y);
    CHECK(bullet.velocity.x == x && bullet.velocity.y == y);
    M_Teardown();
}

TEST(sakuyas_focus_arc_spreads_about_its_angle)
{
    M_Setup("sakuya_focus");
    const PLAYER_CHARACTER *const sakuya = &g_PlayerCharacterSakuya;
    m_Focus.radius = 50.0f;
    m_Focus.spread = MATH_HALF_PI;
    CHECK(sakuya->is_near(SIDE_P1, M_FromPlayer(30.0f, 10.0f)));
    CHECK(!sakuya->is_near(SIDE_P1, M_FromPlayer(0.0f, 30.0f)));
    CHECK(!sakuya->is_near(SIDE_P1, M_FromPlayer(-30.0f, 0.0f)));
    CHECK(!sakuya->is_near(SIDE_P1, M_FromPlayer(60.0f, 0.0f)));
    m_Focus.angle = 3.0f;
    CHECK(sakuya->is_near(SIDE_P1, M_FromPlayer(-30.0f, -1.0f)));
    M_Teardown();
}

TEST(sakuyas_combo_spends_its_cost_per_attack)
{
    M_Setup("sakuya_combo");
    const int32_t cost = (45 - g_Session->rank.value) * 2;
    PLAYER_COMBO combo = { .extra_points = cost + 1 };
    g_PlayerCharacterSakuya.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 1);
    M_Teardown();
}

// Youmu

TEST(youmus_slash_rises_from_the_player_and_slows_it_for_15_frames)
{
    M_Setup("youmu_slash");
    const PLAYER_CHARACTER *const youmu = &g_PlayerCharacterYoumu;
    const SHOT shot = { .frame = 1, .speed = 8.0f, .sound = -1 };
    PLAYER_BULLET bullet = {};
    CHECK(!youmu->shots.fire[3](SIDE_P1, &bullet, 0, &shot));
    CHECK(youmu->shots.fire[3](SIDE_P1, &bullet, 1, &shot));
    CHECK(bullet.velocity.x == 0.0f && bullet.velocity.y == -24.0f);
    const PLAYER *const player = &g_Players[SIDE_P1];
    CHECK(player->move.character_scale_x == 0.5f);
    CHECK(player->move.character_scale_y == 0.5f);
    bullet.timer = M_Bullet((VEC3) {}, (VEC3) {}, 14).timer;
    CHECK(!youmu->shots.update[4](SIDE_P1, &bullet));
    CHECK(bullet.pos.y == player->pos.y - 24.0f);
    CHECK(bullet.velocity.y == -25.0f);
    CHECK(player->move.character_scale_x == 0.5f);
    bullet.timer = M_Bullet((VEC3) {}, (VEC3) {}, 15).timer;
    youmu->shots.update[4](SIDE_P1, &bullet);
    CHECK(player->move.character_scale_x == 1.0f);
    M_Teardown();
}

TEST(youmus_slash_damages_and_clears_a_box_that_widens_with_its_age)
{
    M_Setup("youmu_boxes");
    PLAYER_BULLET bullet = M_Bullet((VEC3) {}, (VEC3) {}, 16);
    const PLAYER *const player = &g_Players[SIDE_P1];
    const int32_t areas = player->areas.active_count;
    g_PlayerCharacterYoumu.shots.update[4](SIDE_P1, &bullet);
    CHECK_EQ_INT(player->areas.active_count, areas + 2);
    const PLAYER_AREA *const damage = player->areas.active[areas];
    CHECK_EQ_INT(damage->kind, (int32_t)PLAYER_AREA_DAMAGE);
    CHECK_EQ_INT(damage->damage, 15);
    CHECK(damage->width == 48.0f);
    CHECK(damage->height == 20.0f);
    CHECK(damage->x == player->pos.x);
    CHECK(damage->y == player->pos.y - 16.0f);
    const PLAYER_AREA *const clear = player->areas.active[areas + 1];
    CHECK_EQ_INT(clear->kind, (int32_t)PLAYER_AREA_CLEAR);
    CHECK(clear->height == 15.0f);
    bullet.state = PLAYER_BULLET_HIT;
    g_PlayerCharacterYoumu.shots.update[4](SIDE_P1, &bullet);
    CHECK_EQ_INT(player->areas.active_count, areas + 2);
    M_Teardown();
}

TEST(youmus_slash_passes_over_what_it_hits)
{
    PLAYER_BULLET bullet = {};
    CHECK(g_PlayerCharacterYoumu.shots.hit[2](SIDE_P1, &bullet, (VEC3) {}));
}

TEST(youmus_combo_spends_70_per_attack)
{
    M_Setup("youmu_combo");
    const int32_t need = 70 - g_Session->rank.value * 3;
    PLAYER_COMBO combo = { .extra_points = need };
    g_PlayerCharacterYoumu.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, need - 70);
    M_Teardown();
}

// Reisen

TEST(reisens_focus_circle_sits_half_a_radius_beside_the_player)
{
    M_Setup("reisen_focus");
    const PLAYER_CHARACTER *const reisen = &g_PlayerCharacterReisen;
    m_Focus.radius = 40.0f;
    CHECK(reisen->is_near(SIDE_P1, M_FromPlayer(30.0f, 5.0f)));
    CHECK(reisen->is_near(SIDE_P1, M_FromPlayer(0.0f, 15.0f)));
    CHECK(!reisen->is_near(SIDE_P1, M_FromPlayer(30.0f, 25.0f)));
    CHECK(!reisen->is_near(SIDE_P1, M_FromPlayer(0.0f, -50.0f)));
    M_Teardown();
}

TEST(reisens_combo_spends_its_cost_per_attack)
{
    M_Setup("reisen_combo");
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    PLAYER_COMBO combo = { .extra_points = cost * 3 };
    g_PlayerCharacterReisen.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 0);
    M_Teardown();
}

// Cirno

TEST(cirnos_combo_spends_its_cost_per_attack)
{
    M_Setup("cirno_combo");
    const int32_t cost = 25 - g_Session->rank.value / 2;
    PLAYER_COMBO combo = { .extra_points = cost * 2 + cost - 1 };
    g_PlayerCharacterCirno.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, cost - 1);
    M_Teardown();
}

// Lyrica

TEST(lyricas_shots_fire_from_the_effect_or_while_it_does_not_run)
{
    M_Setup("lyrica_shots");
    const PLAYER_CHARACTER *const lyrica = &g_PlayerCharacterLyrica;
    const SHOT shot = { .frame = 2, .speed = 6.0f, .sound = -1 };
    PLAYER_BULLET bullet = {};
    EFFECT *const effect = EffectPool_GetReserved(SIDE_P1, 5);
    CHECK(!lyrica->shots.fire[4](SIDE_P1, &bullet, 1, &shot));
    CHECK(!effect->active);
    CHECK(!lyrica->shots.fire[4](SIDE_P1, &bullet, 2, &shot));
    CHECK(effect->active);
    CHECK_EQ_INT(effect->type, EFFECT_SHOT_SOURCE);
    CHECK(effect->pos.x == g_Players[SIDE_P1].pos.x);
    CHECK(effect->pos.y == g_Players[SIDE_P1].pos.y);
    effect->active = false;
    CHECK(!lyrica->shots.fire[5](SIDE_P1, &bullet, 1, &shot));
    CHECK(lyrica->shots.fire[5](SIDE_P1, &bullet, 2, &shot));
    effect->active = true;
    CHECK(!lyrica->shots.fire[5](SIDE_P1, &bullet, 2, &shot));
    effect->pos = (VEC3) { 10.0f, 200.0f, 0.0f };
    CHECK(!lyrica->shots.fire[6](SIDE_P1, &bullet, 1, &shot));
    CHECK(lyrica->shots.fire[6](SIDE_P1, &bullet, 2, &shot));
    CHECK(bullet.pos.x == 10.0f && bullet.pos.y == 200.0f);
    CHECK(bullet.velocity.x == 0.0f && bullet.velocity.y == -6.0f);
    CHECK(bullet.angle == -MATH_HALF_PI);
    effect->active = false;
    M_Teardown();
}

TEST(lyricas_focus_band_reaches_up_and_down_the_play_area)
{
    M_Setup("lyrica_focus");
    const PLAYER_CHARACTER *const lyrica = &g_PlayerCharacterLyrica;
    m_Focus.radius = 20.0f;
    CHECK(lyrica->is_near(SIDE_P1, M_FromPlayer(19.0f, -300.0f)));
    CHECK(lyrica->is_near(SIDE_P1, M_FromPlayer(-19.0f, 30.0f)));
    CHECK(!lyrica->is_near(SIDE_P1, M_FromPlayer(21.0f, 0.0f)));
    M_Teardown();
}

TEST(lyricas_combo_spends_less_than_it_needs)
{
    M_Setup("lyrica_combo");
    const int32_t rank = g_Session->rank.value;
    PLAYER_COMBO combo = { .extra_points = 100 - rank * 3 };
    g_PlayerCharacterLyrica.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 100 - rank * 3 - (28 - rank) * 5);
    M_Teardown();
}

// Mystia

TEST(mystias_focus_circle_sits_one_and_a_half_radii_above_her)
{
    M_Setup("mystia_focus");
    const PLAYER_CHARACTER *const mystia = &g_PlayerCharacterMystia;
    m_Focus.radius = 20.0f;
    CHECK(mystia->is_near(SIDE_P1, M_FromPlayer(0.0f, -45.0f)));
    CHECK(mystia->is_near(SIDE_P1, M_FromPlayer(15.0f, -30.0f)));
    CHECK(!mystia->is_near(SIDE_P1, M_FromPlayer(0.0f, -5.0f)));
    CHECK(!mystia->is_near(SIDE_P1, M_FromPlayer(0.0f, 0.0f)));
    M_Teardown();
}

TEST(mystias_attacks_cost_5_spirit_points_down_to_0)
{
    M_Setup("mystia_combo");
    const int32_t cost = 200 - g_Session->rank.value * 3;
    PLAYER_COMBO combo = { .extra_points = cost * 2, .spirit_points = 7 };
    g_PlayerCharacterMystia.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 0);
    CHECK_EQ_INT(combo.spirit_points, 0);
    combo = (PLAYER_COMBO) { .extra_points = cost, .spirit_points = 7 };
    g_PlayerCharacterMystia.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.spirit_points, 2);
    M_Teardown();
}

// Tewi

TEST(tewis_focus_circle_sits_beside_the_player_away_from_pos)
{
    M_Setup("tewi_focus");
    const PLAYER_CHARACTER *const tewi = &g_PlayerCharacterTewi;
    m_Focus.radius = 40.0f;
    CHECK(tewi->is_near(SIDE_P1, M_FromPlayer(0.0f, 5.0f)));
    CHECK(tewi->is_near(SIDE_P1, M_FromPlayer(0.0f, -5.0f)));
    CHECK(!tewi->is_near(SIDE_P1, M_FromPlayer(0.0f, 10.0f)));
    CHECK(!tewi->is_near(SIDE_P1, M_FromPlayer(30.0f, 0.0f)));
    M_Teardown();
}

TEST(tewis_combo_spends_its_cost_per_attack)
{
    M_Setup("tewi_combo");
    const int32_t cost = 100 - g_Session->rank.value * 3;
    PLAYER_COMBO combo = { .extra_points = cost * 2 + 1 };
    g_PlayerCharacterTewi.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 1);
    M_Teardown();
}

// Yuuka

TEST(yuukas_focus_circle_has_six_petals_around_it)
{
    M_Setup("yuuka_focus");
    const PLAYER_CHARACTER *const yuuka = &g_PlayerCharacterYuuka;
    m_Focus.radius = 20.0f;
    CHECK(yuuka->is_near(SIDE_P1, M_FromPlayer(19.0f, 0.0f)));
    CHECK(yuuka->is_near(SIDE_P1, M_FromPlayer(30.0f, 0.0f)));
    CHECK(yuuka->is_near(SIDE_P1, M_FromPlayer(-15.0f, 26.0f)));
    CHECK(!yuuka->is_near(SIDE_P1, M_FromPlayer(21.65f, 12.5f)));
    CHECK(!yuuka->is_near(SIDE_P1, M_FromPlayer(45.0f, 0.0f)));
    m_Focus.angle = MATH_PI_RATIO(1, 6);
    CHECK(yuuka->is_near(SIDE_P1, M_FromPlayer(21.65f, 12.5f)));
    M_Teardown();
}

TEST(yuukas_combo_spends_its_cost_per_attack)
{
    M_Setup("yuuka_combo");
    const int32_t cost = (30 - g_Session->rank.value) * 2;
    PLAYER_COMBO combo = { .extra_points = cost * 3 };
    g_PlayerCharacterYuuka.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 0);
    M_Teardown();
}

// Aya

TEST(ayas_shots_curl_either_way_as_they_slow_down)
{
    M_Setup("aya_shots");
    const PLAYER_CHARACTER *const aya = &g_PlayerCharacterAya;
    const VEC3 up = { 0.0f, -5.0f, 0.0f };
    PLAYER_BULLET right = M_Bullet((VEC3) {}, up, 1);
    right.angle = -MATH_HALF_PI;
    CHECK(!aya->shots.update[6](SIDE_P1, &right));
    CHECK(M_Near(right.angle, -MATH_HALF_PI + 0.07853982f));
    CHECK(M_Near(right.speed, 4.8f));
    CHECK(M_Near(right.velocity.x, cosf(right.angle) * 4.8f));
    CHECK(right.velocity.x > 0.0f);
    PLAYER_BULLET left = M_Bullet((VEC3) {}, up, 1);
    left.angle = -MATH_HALF_PI;
    CHECK(!aya->shots.update[7](SIDE_P1, &left));
    CHECK(M_Near(left.angle, -MATH_HALF_PI - 0.07853982f));
    CHECK(M_Near(left.velocity.y, sinf(left.angle) * 4.8f));
    CHECK(left.velocity.x < 0.0f);
    M_Teardown();
}

TEST(ayas_focus_arc_spreads_about_its_angle)
{
    M_Setup("aya_focus");
    const PLAYER_CHARACTER *const aya = &g_PlayerCharacterAya;
    m_Focus.radius = 50.0f;
    m_Focus.spread = 1.0f;
    CHECK(aya->is_near(SIDE_P1, M_FromPlayer(40.0f, 0.0f)));
    CHECK(!aya->is_near(SIDE_P1, M_FromPlayer(0.0f, 40.0f)));
    M_Teardown();
}

TEST(ayas_combo_spends_its_cost_per_attack)
{
    M_Setup("aya_combo");
    const int32_t cost = (25 - g_Session->rank.value) * 4;
    PLAYER_COMBO combo = { .extra_points = cost * 2 + cost - 1 };
    g_PlayerCharacterAya.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, cost - 1);
    M_Teardown();
}

// Medicine

TEST(medicines_focus_area_is_a_pentagram_from_the_effects_angle)
{
    M_Setup("medicine_focus");
    const PLAYER_CHARACTER *const medicine = &g_PlayerCharacterMedicine;
    m_Focus.radius = 40.0f;
    m_Focus.angle = -MATH_HALF_PI;
    CHECK(medicine->is_near(SIDE_P1, M_FromPlayer(0.0f, 0.0f)));
    CHECK(medicine->is_near(SIDE_P1, M_FromPlayer(0.0f, -38.0f)));
    CHECK(medicine->is_near(SIDE_P1, M_FromPlayer(22.0f, 30.0f)));
    CHECK(medicine->is_near(SIDE_P1, M_FromPlayer(-36.0f, -12.0f)));
    CHECK(!medicine->is_near(SIDE_P1, M_FromPlayer(0.0f, -41.0f)));
    CHECK(!medicine->is_near(SIDE_P1, M_FromPlayer(0.0f, 20.0f)));
    CHECK(!medicine->is_near(SIDE_P1, M_FromPlayer(20.0f, -20.0f)));
    m_Focus.angle = MATH_HALF_PI;
    CHECK(medicine->is_near(SIDE_P1, M_FromPlayer(0.0f, 38.0f)));
    CHECK(!medicine->is_near(SIDE_P1, M_FromPlayer(0.0f, -20.0f)));
    M_Teardown();
}

TEST(medicines_combo_spends_its_cost_per_attack)
{
    M_Setup("medicine_combo");
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    PLAYER_COMBO combo = { .extra_points = cost * 2 };
    g_PlayerCharacterMedicine.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 0);
    M_Teardown();
}

// Komachi

TEST(komachis_shots_aim_at_the_orb_target_or_straight_up)
{
    M_Setup("komachi_shots");
    const SHOT_FIRE fire = g_PlayerCharacterKomachi.shots.fire[7];
    const SHOT shot = {
        .frame = 3,
        .angle = 0.25f,
        .speed = 4.0f,
        .sound = -1,
    };
    PLAYER_BULLET bullet = {};
    CHECK(!fire(SIDE_P1, &bullet, 2, &shot));
    CHECK(fire(SIDE_P1, &bullet, 3, &shot));
    CHECK(M_Near(bullet.angle, -MATH_HALF_PI));
    CHECK(M_Near(bullet.velocity.y, -4.0f));
    M_Player(SIDE_P1)->orb_target = M_FromPlayer(100.0f, 0.0f);
    bullet = (PLAYER_BULLET) {};
    CHECK(fire(SIDE_P1, &bullet, 3, &shot));
    CHECK(M_Near(bullet.angle, 0.25f));
    CHECK(M_Near(bullet.velocity.x, cosf(0.25f) * 4.0f));
    CHECK(M_Near(bullet.velocity.y, sinf(0.25f) * 4.0f));
    M_Teardown();
}

TEST(komachis_combo_spends_its_cost_per_attack)
{
    M_Setup("komachi_combo");
    const int32_t cost = (40 - g_Session->rank.value) * 4;
    PLAYER_COMBO combo = { .extra_points = cost + 2 };
    g_PlayerCharacterKomachi.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 2);
    M_Teardown();
}

// Eiki

TEST(eikis_combo_spends_its_cost_per_attack)
{
    M_Setup("eiki_combo");
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    PLAYER_COMBO combo = { .extra_points = cost * 2 + cost - 1 };
    g_PlayerCharacterEiki.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, cost - 1);
    M_Teardown();
}

// Merlin

TEST(merlins_focus_band_reaches_across_the_play_area)
{
    M_Setup("merlin_focus");
    const PLAYER_CHARACTER *const merlin = &g_PlayerCharacterMerlin;
    m_Focus.radius = 20.0f;
    CHECK(merlin->is_near(SIDE_P1, M_FromPlayer(-150.0f, 19.0f)));
    CHECK(merlin->is_near(SIDE_P1, M_FromPlayer(100.0f, -19.0f)));
    CHECK(!merlin->is_near(SIDE_P1, M_FromPlayer(0.0f, 21.0f)));
    M_Teardown();
}

TEST(merlins_combo_spends_less_than_it_needs)
{
    M_Setup("merlin_combo");
    const int32_t rank = g_Session->rank.value;
    PLAYER_COMBO combo = { .extra_points = 100 - rank * 3 };
    g_PlayerCharacterMerlin.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 100 - rank * 3 - (28 - rank) * 5);
    M_Teardown();
}

// Lunasa

TEST(lunasas_focus_cross_reaches_across_and_up_and_down)
{
    M_Setup("lunasa_focus");
    const PLAYER_CHARACTER *const lunasa = &g_PlayerCharacterLunasa;
    m_Focus.radius = 20.0f;
    CHECK(lunasa->is_near(SIDE_P1, M_FromPlayer(19.0f, -300.0f)));
    CHECK(lunasa->is_near(SIDE_P1, M_FromPlayer(-150.0f, 19.0f)));
    CHECK(!lunasa->is_near(SIDE_P1, M_FromPlayer(21.0f, 21.0f)));
    M_Teardown();
}

TEST(lunasas_combo_spends_its_cost_per_attack)
{
    M_Setup("lunasa_combo");
    const int32_t cost = 80 - g_Session->rank.value * 3;
    PLAYER_COMBO combo = { .extra_points = cost * 2 + 5 };
    g_PlayerCharacterLunasa.combo(SIDE_P1, (VEC3) {}, &combo);
    CHECK_EQ_INT(combo.extra_points, 5);
    M_Teardown();
}
