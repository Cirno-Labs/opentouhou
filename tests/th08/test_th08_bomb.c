#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/enemy/pool.h"
#include "th08/game_time.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <string.h>

#define M_ORB_COUNT 16
#define M_RING_FIRST_SLOT 4

static const VEC3 m_Player = { 192.0f, 384.0f, 0.0f };
static const VEC3 m_NoTarget = { -999.0f, -999.0f, 0.0f };
static const VEC3 m_Target = { 100.0f, 80.0f, 0.0f };

static void M_SetUp(const uint8_t character)
{
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Random_Seed(7);
    GameTime_Resume();
    Sound_Reset();
    Session_Reset();
    Session_SetCharacter(character);
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_ScreenEffect, 0, sizeof(fake_ScreenEffect));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
    memset(&fake_EnemyPoolState, 0, sizeof(fake_EnemyPoolState));
    Bomb_Reset();
}

static void M_TearDown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
}

// Runs the bomb through frames updates.
static void M_Frames(const int32_t frames, const VEC3 target)
{
    for (int32_t i = 0; i < frames; i++) {
        Bomb_Update(m_Player, target);
    }
}

static const PLAYER_AREA *M_LastHitbox(void)
{
    const int32_t i = (fake_Player.bomb_hitbox_count - 1) % PLAYER_AREA_COUNT;
    return &fake_PlayerState.bomb_hitboxes[i];
}

static const PLAYER_AREA *M_LastHitArea(void)
{
    const int32_t i = (fake_Player.hit_area_count - 1) % PLAYER_AREA_COUNT;
    return &fake_PlayerState.hit_areas[i];
}

// Checks the last bomb banner: its face, its name and its sprite.
static void M_CheckBanner(
    const int32_t face, const STRING name, const int32_t sprite)
{
    CHECK_EQ_INT(fake_SpellCard.bomb_name_face, face);
    CHECK_EQ_STR(fake_SpellCard.bomb_name, g_Strings[name]);
    CHECK_EQ_INT(fake_SpellCard.bomb_name_sprite, sprite);
}

TEST(a_bomb_shows_its_name_with_the_face_of_its_character)
{
    M_SetUp(SHOT_TYPE_BARRIER_TEAM);
    Bomb_Start(false, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(fake_SpellCard.bomb_name_count, 1);
    M_CheckBanner(0, STRING_BOMB_REIMU, 0);
    Bomb_Start(true, false, m_Player, m_NoTarget);
    M_CheckBanner(1, STRING_BOMB_YUKARI, 0);
    Bomb_Start(true, true, m_Player, m_NoTarget);
    M_CheckBanner(1, STRING_BOMB_YUKARI_LAST_WORD, 1);
    M_TearDown();
}

TEST(youmus_last_word_shows_the_bombs_banner_sprite)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    Bomb_Start(false, true, m_Player, m_NoTarget);
    M_CheckBanner(0, STRING_BOMB_YOUMU_LAST_WORD, 0);
    M_TearDown();
}

TEST(the_dissolve_bomb_shows_its_name_without_a_portrait)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    Bomb_StartDissolve(m_Player, m_NoTarget);
    M_CheckBanner(-1, STRING_BOMB_DISSOLVE, 0);
    M_TearDown();
}

// Reimu

TEST(reimu_fans_out_sixteen_orbs_with_their_areas)
{
    M_SetUp(SHOT_TYPE_BARRIER_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, false, m_Player, m_NoTarget);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(result.invulnerable_frames, 260);
    CHECK(result.speed_scale == 1.0f);
    CHECK_EQ_INT(g_Bomb->duration, 200);
    CHECK_EQ_INT(fake_Item.collect_all_count, 1);
    CHECK_EQ_INT(fake_Player.hit_area_count, M_ORB_COUNT);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, M_ORB_COUNT);
    const PLAYER_AREA *const hitbox = &fake_PlayerState.bomb_hitboxes[0];
    CHECK(hitbox->radius == 64.0f);
    CHECK_EQ_INT(hitbox->damage, 5);
    CHECK_EQ_INT(hitbox->damage_interval, 2);
    CHECK_EQ_INT(hitbox->max_damage, 200);
    CHECK_EQ_INT(hitbox->frames_left, 200);
    CHECK(hitbox->laser);
    CHECK(fake_PlayerState.hit_areas[0].radius == 96.0f);
    CHECK(fake_Effect.spawns[0].type == EFFECT_SHOCKWAVE);
    // The orbs circle out and their hitboxes follow them.
    M_Frames(10, m_NoTarget);
    CHECK(
        g_Bomb->parts[0].pos.x != m_Player.x
        || g_Bomb->parts[0].pos.y != m_Player.y);
    CHECK(fake_PlayerState.bomb_hitboxes[3].x == g_Bomb->parts[3].pos.x);
    CHECK(fake_PlayerState.hit_areas[3].y == g_Bomb->parts[3].pos.y);
    M_TearDown();
}

TEST(reimu_orbs_home_in_and_burst_before_the_end)
{
    M_SetUp(SHOT_TYPE_REIMU);
    Bomb_Start(false, false, m_Player, m_Target);
    M_Frames(40, m_Target);
    const int32_t areas = fake_Player.hit_area_count;
    M_Frames(1, m_Target);
    // Each orb clears a circle of 128 every frame after the spin.
    CHECK_EQ_INT(fake_Player.hit_area_count, areas + M_ORB_COUNT);
    CHECK(M_LastHitArea()->radius == 128.0f);
    CHECK(g_Bomb->parts[0].state == BOMB_PART_FLYING);
    // An orb that dealt 200 bursts.
    fake_PlayerState.bomb_hitboxes[0].hits = 200;
    M_Frames(1, m_Target);
    CHECK(g_Bomb->parts[0].state == BOMB_PART_BURST);
    CHECK(!fake_PlayerState.bomb_hitboxes[0].active);
    CHECK(!fake_PlayerState.hit_areas[0].active);
    CHECK_EQ_INT(M_LastHitbox()->damage, 500);
    CHECK_EQ_INT(M_LastHitbox()->damage_interval, 4);
    CHECK_EQ_INT(M_LastHitbox()->frames_left, 12);
    CHECK(M_LastHitbox()->radius_growth == 12.8f);
    // The rest burst 30 frames before the end.
    M_Frames(127, m_Target);
    CHECK(g_Bomb->parts[1].state == BOMB_PART_FLYING);
    M_Frames(1, m_Target);
    CHECK(g_Bomb->parts[1].state == BOMB_PART_BURST);
    CHECK(g_Bomb->parts[15].state == BOMB_PART_BURST);
    M_TearDown();
}

TEST(the_bomb_stops_after_its_duration)
{
    M_SetUp(SHOT_TYPE_REIMU);
    Bomb_Start(false, false, m_Player, m_NoTarget);
    M_Frames(199, m_NoTarget);
    CHECK(g_Bomb->running);
    const BOMB_RESULT result = Bomb_Update(m_Player, m_NoTarget);
    CHECK(!g_Bomb->running);
    CHECK(result.speed_scale == 1.0f);
    M_TearDown();
}

TEST(reimus_last_word_drops_seals_on_the_target)
{
    M_SetUp(SHOT_TYPE_BARRIER_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, true, m_Player, m_Target);
    CHECK(g_Bomb->last_word);
    CHECK_EQ_INT(result.invulnerable_frames, 260);
    CHECK_EQ_INT(g_Bomb->duration, 200);
    M_Frames(39, m_Target);
    const int32_t hitboxes = fake_Player.bomb_hitbox_count;
    M_Frames(1, m_Target);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, hitboxes + 1);
    const PLAYER_AREA *const seal = M_LastHitbox();
    CHECK(seal->x == m_Target.x);
    CHECK(seal->y == m_Target.y);
    CHECK_EQ_INT(seal->damage, 400);
    CHECK_EQ_INT(seal->damage_interval, 2);
    CHECK_EQ_INT(seal->frames_left, 15);
    CHECK(g_Bomb->parts[M_ORB_COUNT].pos.x == m_Target.x);
    CHECK_EQ_INT(g_Bomb->spawn_count, 1);
    M_Frames(19, m_Target);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, hitboxes + 1);
    M_Frames(1, m_Target);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, hitboxes + 2);
    // The orbs burst in turn from 40 frames before the end, the last first.
    M_Frames(84, m_Target);
    CHECK(g_Bomb->parts[15].state == BOMB_PART_FLYING);
    M_Frames(1, m_Target);
    CHECK(g_Bomb->parts[15].state == BOMB_PART_BURST);
    CHECK(g_Bomb->parts[14].state == BOMB_PART_FLYING);
    CHECK_EQ_INT(M_LastHitbox()->damage, 25);
    CHECK_EQ_INT(M_LastHitbox()->max_damage, 50);
    M_TearDown();
}

// Yukari

TEST(yukari_starts_a_ring_every_ten_frames)
{
    M_SetUp(SHOT_TYPE_BARRIER_TEAM);
    const BOMB_RESULT result = Bomb_Start(true, false, m_Player, m_NoTarget);
    CHECK(g_Bomb->youkai);
    CHECK_EQ_INT(result.invulnerable_frames, 200);
    CHECK_EQ_INT(g_Bomb->duration, 150);
    CHECK(fake_Effect.reserved_types[M_RING_FIRST_SLOT] == EFFECT_RING);
    CHECK(fake_Effect.reserved[M_RING_FIRST_SLOT].update != nullptr);
    CHECK_EQ_INT(fake_Effect.reserved[M_RING_FIRST_SLOT].ring.segments, 0x2c);
    CHECK(M_LastHitbox()->radius == 100.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 70);
    CHECK_EQ_INT(M_LastHitbox()->damage_interval, 5);
    CHECK_EQ_INT(M_LastHitArea()->frames_left, 40);
    M_Frames(30, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 4);
    CHECK(fake_Effect.reserved_types[M_RING_FIRST_SLOT + 3] == EFFECT_RING);
    M_TearDown();
}

TEST(yukaris_ring_strikes_with_four_boxes)
{
    M_SetUp(SHOT_TYPE_YUKARI);
    Bomb_Start(true, false, m_Player, m_NoTarget);
    EFFECT *const ring = &fake_Effect.reserved[M_RING_FIRST_SLOT];
    ring->origin = m_Player;
    ring->angle = 0.0f;
    ring->ring.width = 8.0f;
    const int32_t hitboxes = fake_Player.bomb_hitbox_count;
    Timer_Set(&ring->timer, 39);
    CHECK(ring->update(ring));
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, hitboxes);
    ring->radius = 100.0f;
    ring->ring.width = 8.0f;
    Timer_Set(&ring->timer, 40);
    CHECK(ring->update(ring));
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, hitboxes + 4);
    const PLAYER_AREA *const box = M_LastHitbox();
    CHECK_EQ_INT(box->damage, 60);
    CHECK_EQ_INT(box->frames_left, 70);
    CHECK_EQ_INT(box->damage_interval, 4);
    CHECK(box->height == 32.0f);
    CHECK_EQ_INT(M_LastHitArea()->frames_left, 100);
    CHECK(M_LastHitArea()->angle == box->angle);
    M_TearDown();
}

TEST(yukaris_last_word_closes_wider_turning_rings)
{
    M_SetUp(SHOT_TYPE_BARRIER_TEAM);
    const BOMB_RESULT result = Bomb_Start(true, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 300);
    CHECK_EQ_INT(g_Bomb->duration, 250);
    CHECK_EQ_INT(M_LastHitArea()->frames_left, 100);
    M_Frames(10, m_NoTarget);
    CHECK_EQ_INT(M_LastHitArea()->frames_left, 40);
    EFFECT *const ring = &fake_Effect.reserved[M_RING_FIRST_SLOT + 1];
    CHECK_EQ_INT(ring->ring.segments, 0x36);
    ring->angle = 0.0f;
    Timer_Set(&ring->timer, 0);
    CHECK(ring->update(ring));
    // The second ring turns the other way from the first, and starts 32
    // wider.
    CHECK(ring->angle > 0.0f);
    CHECK(ring->radius == 32.0f + 192.0f - (32.0f + 384.0f));
    const int32_t hitboxes = fake_Player.bomb_hitbox_count;
    Timer_Set(&ring->timer, 50);
    CHECK(ring->update(ring));
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, hitboxes + 4);
    CHECK_EQ_INT(M_LastHitbox()->frames_left, 100);
    CHECK_EQ_INT(M_LastHitbox()->damage_interval, 2);
    CHECK_EQ_INT(M_LastHitArea()->frames_left, 150);
    M_TearDown();
}

// Marisa

TEST(marisas_beam_slows_her_and_strikes_three_frames_in_four)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 350);
    CHECK(result.speed_scale == 0.2f);
    CHECK_EQ_INT(g_Bomb->duration, 300);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 0);
    M_Frames(1, m_NoTarget);
    CHECK_EQ_INT(fake_Player.hit_area_count, 1);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 2);
    const PLAYER_AREA *const beam = &fake_PlayerState.bomb_hitboxes[0];
    CHECK(beam->width == 128.0f);
    CHECK(beam->height == m_Player.y);
    CHECK(beam->y == m_Player.y / 2.0f);
    CHECK_EQ_INT(beam->damage, 12);
    CHECK(beam->laser);
    CHECK(M_LastHitbox()->width == 384.0f);
    CHECK(M_LastHitbox()->x == 192.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 6);
    CHECK(M_LastHitArea()->width == 384.0f);
    M_Frames(3, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 6);
    M_Frames(296, m_NoTarget);
    CHECK(!g_Bomb->running);
    CHECK(Bomb_Update(m_Player, m_NoTarget).speed_scale == 1.0f);
    M_TearDown();
}

TEST(marisas_beam_places_its_sprites_with_x87_rounding)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    Bomb_Start(false, false, m_Player, m_NoTarget);
    M_Frames(1, m_NoTarget);
    static const ANM_SPRITE sprite = { .width = 384.0f };
    // The test stands in for the bomb's script, which sets the sprites.
    ANM_VM *const vms = (ANM_VM *)g_Bomb->parts[0].vms;
    for (int32_t i = 0; i < 5; i++) {
        vms[i].sprite_data = &sprite;
        vms[i].scale_x = 1.0f;
    }
    const ANM_VM *const vm = &vms[3];
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Bomb_Draw(m_Player, &draw);
    // sin(angle) * 384 from the unrounded sine; rounding the sine to float
    // first gives -0x1.779bd4p+8.
    const float y = m_Player.y + -0x1.779bd2p+8f / 2.0f;
    CHECK(vm->pos.y == g_Playfield->area.y + y);
    M_TearDown();
}

TEST(marisas_last_word_sends_a_ring_out_every_ten_frames)
{
    M_SetUp(SHOT_TYPE_MARISA);
    const BOMB_RESULT result = Bomb_Start(false, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 380);
    CHECK(result.speed_scale == 0.2f);
    CHECK_EQ_INT(g_Bomb->duration, 350);
    CHECK_EQ_INT(g_Bomb->spawn_count, 1);
    CHECK(fake_Effect.reserved_types[M_RING_FIRST_SLOT] == EFFECT_RING_FADE);
    const EFFECT *const ring = &fake_Effect.reserved[M_RING_FIRST_SLOT];
    CHECK_EQ_INT(ring->ring.segments, 0x20);
    CHECK(ring->vm.move_to.x == 128.0f);
    CHECK(ring->vm.scale_to.x == 64.0f);
    CHECK_EQ_INT(ring->vm.interp_length[ANM_INTERP_ALPHA], 30);
    M_Frames(10, m_NoTarget);
    CHECK_EQ_INT(g_Bomb->spawn_count, 2);
    CHECK(
        fake_Effect.reserved_types[M_RING_FIRST_SLOT + 1] == EFFECT_RING_FADE);
    CHECK_EQ_INT(M_LastHitbox()->damage, 7);
    M_TearDown();
}

// Alice

TEST(alices_doll_flies_to_the_middle_and_bursts)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    fake_PlayerState.options[0].pos = (VEC3) { 100.0f, 300.0f, 0.0f };
    const BOMB_RESULT result = Bomb_Start(true, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 250);
    CHECK_EQ_INT(g_Bomb->duration, 210);
    const PLAYER_OPTION *const doll = &fake_PlayerState.options[0];
    CHECK(doll->pos.x == 100.0f);
    CHECK(M_LastHitbox()->radius == 32.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 40);
    M_Frames(30, m_NoTarget);
    CHECK(doll->pos.x > 100.0f && doll->pos.x < 192.0f);
    M_Frames(30, m_NoTarget);
    CHECK(doll->pos.x == 192.0f && doll->pos.y == 224.0f);
    CHECK(fake_Effect.spawns[0].type == EFFECT_RING_FULL);
    M_Frames(30, m_NoTarget);
    CHECK_EQ_INT(M_LastHitbox()->damage, 70);
    CHECK_EQ_INT(M_LastHitbox()->damage_interval, 5);
    CHECK_EQ_INT(M_LastHitbox()->frames_left, 110);
    CHECK(M_LastHitbox()->radius_growth == 5.0f);
    const int32_t burst = fake_Effect.spawn_count - 3;
    CHECK(fake_Effect.spawns[burst].type == EFFECT_BOMB_RING + 1);
    CHECK(fake_Effect.effects[burst].update != nullptr);
    CHECK(fake_Effect.spawns[burst + 2].type == EFFECT_BOMB_RING + 3);
    M_Frames(60, m_NoTarget);
    CHECK_EQ_INT(doll->vm.color >> 24, 0);
    CHECK(doll->state != PLAYER_OPTION_STARTING);
    M_Frames(59, m_NoTarget);
    CHECK(doll->state == PLAYER_OPTION_STARTING);
    M_TearDown();
}

TEST(alices_rings_widen_over_forty_frames)
{
    M_SetUp(SHOT_TYPE_ALICE);
    Bomb_Start(false, false, m_Player, m_NoTarget);
    M_Frames(90, m_NoTarget);
    EFFECT *const ring = &fake_Effect.effects[fake_Effect.spawn_count - 3];
    Timer_Set(&ring->timer, 40);
    ring->ring.width = 8.0f;
    CHECK(ring->update(ring));
    CHECK(ring->radius == 256.0f);
    CHECK(ring->ring.width == 10.0f);
    CHECK(ring->ring.radius_y == 64.0f);
    CHECK_EQ_INT(ring->ring.segments, 0x40);
    M_TearDown();
}

TEST(alices_last_word_sends_rings_to_the_corners)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    const BOMB_RESULT result = Bomb_Start(true, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 280);
    CHECK_EQ_INT(g_Bomb->duration, 230);
    CHECK(fake_PlayerState.options[0].pos.x == m_Player.x);
    M_Frames(120, m_NoTarget);
    const int32_t corner = fake_Effect.spawn_count - 4;
    CHECK(fake_Effect.spawns[corner].type == EFFECT_BOMB_RING + 4);
    CHECK(fake_Effect.spawns[corner].pos.x == 64.0f);
    CHECK_EQ_INT(fake_Effect.spawns[corner].color, 0xff0000f0u);
    EFFECT *const octagon = &fake_Effect.effects[corner];
    Timer_Set(&octagon->timer, 40);
    CHECK(octagon->update(octagon));
    CHECK(octagon->radius == 192.0f);
    CHECK_EQ_INT(octagon->ring.segments, 8);
    CHECK_EQ_INT(M_LastHitbox()->damage, 70);
    M_Frames(109, m_NoTarget);
    CHECK(fake_PlayerState.options[0].state == PLAYER_OPTION_STARTING);
    M_TearDown();
}

// Sakuya

TEST(sakuya_throws_a_ring_of_knives_two_every_two_frames)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 290);
    CHECK(result.speed_scale == 0.5f);
    CHECK_EQ_INT(g_Bomb->duration, 250);
    CHECK(fake_Effect.spawns[0].type == EFFECT_SPARK);
    M_Frames(20, m_NoTarget);
    CHECK(g_Bomb->parts[0].state == BOMB_PART_FLYING);
    CHECK(g_Bomb->parts[48].state == BOMB_PART_FLYING);
    CHECK(g_Bomb->parts[1].state == BOMB_PART_FREE);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 2);
    CHECK(M_LastHitbox()->radius == 32.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 20);
    CHECK_EQ_INT(M_LastHitbox()->frames_left, 500);
    CHECK_EQ_INT(M_LastHitArea()->frames_left, 500);
    M_Frames(95, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 0x60);
    M_TearDown();
}

TEST(sakuyas_knives_aim_at_the_target_and_burst_on_a_hit)
{
    M_SetUp(SHOT_TYPE_SAKUYA);
    Bomb_Start(false, false, m_Player, m_Target);
    M_Frames(20, m_Target);
    const BOMB_PART *const knife = &g_Bomb->parts[0];
    PLAYER_AREA *const hitbox = &fake_PlayerState.bomb_hitboxes[0];
    M_Frames(35, m_Target);
    // The knife spins in place.
    const VEC3 pos = knife->pos;
    M_Frames(1, m_Target);
    CHECK(knife->pos.x == pos.x && knife->pos.y == pos.y);
    CHECK(hitbox->x == knife->pos.x);
    M_Frames(35, m_Target);
    CHECK(knife->speed > 14.0f);
    hitbox->hits = 1;
    const int32_t spawns = fake_Effect.spawn_count;
    M_Frames(1, m_Target);
    CHECK(!hitbox->active);
    CHECK(!fake_PlayerState.hit_areas[0].active);
    CHECK(knife->hitbox == nullptr);
    CHECK(fake_Effect.spawns[spawns].type == EFFECT_EXPLOSION);
    M_TearDown();
}

TEST(sakuyas_last_word_throws_128_knives_that_ring_as_they_aim)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 350);
    CHECK_EQ_INT(g_Bomb->duration, 320);
    M_Frames(147, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 0x80);
    CHECK_EQ_INT(M_LastHitbox()->damage, 30);
    // Knife 0 aims at its frame 70, at frame 90 of the Last Word.
    EFFECT *const ring = &fake_Effect.effects[1];
    CHECK(fake_Effect.spawns[1].type == EFFECT_BOMB_RING + 5);
    ring->radius = 0.0f;
    CHECK(ring->update(ring));
    CHECK(ring->radius == 8.0f);
    CHECK_EQ_INT(ring->ring.segments, 0xc);
    M_TearDown();
}

// Remilia

TEST(remilia_gathers_her_bats_and_holds_still_then_speeds_up)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    for (int32_t i = 0; i < 4; i++) {
        fake_PlayerState.options[i].center = (VEC3) { 0.0f, 0.0f, 0.0f };
    }
    const BOMB_RESULT result = Bomb_Start(true, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 290);
    CHECK(result.speed_scale == 0.0f);
    CHECK_EQ_INT(g_Bomb->duration, 240);
    CHECK(fake_PlayerState.options[0].center.x == 0.0f);
    M_Frames(30, m_NoTarget);
    CHECK(fake_PlayerState.options[0].center.x > 0.0f);
    CHECK(fake_PlayerState.options[0].center.x < m_Player.x - 32.0f);
    CHECK_EQ_INT(fake_Player.hit_area_count, 0);
    CHECK(Bomb_Update(m_Player, m_NoTarget).speed_scale == 0.0f);
    M_Frames(29, m_NoTarget);
    CHECK(Bomb_Update(m_Player, m_NoTarget).speed_scale == 2.0f);
    CHECK(fake_PlayerState.options[0].center.x == m_Player.x - 32.0f);
    CHECK(fake_PlayerState.options[3].center.x == m_Player.x + 32.0f);
    CHECK(fake_PlayerState.options[1].center.y == m_Player.y - 32.0f);
    CHECK_EQ_INT(fake_PlayerState.options[2].vm.pending_interrupt, 2);
    CHECK(M_LastHitArea()->radius == 96.0f);
    CHECK(fake_Effect.reserved_types[M_RING_FIRST_SLOT] == EFFECT_RING_FADE);
    CHECK(fake_Effect.reserved[M_RING_FIRST_SLOT].ring.waves == 4.0f);
    M_TearDown();
}

TEST(remilias_bomb_clears_a_cross_while_she_fires)
{
    M_SetUp(SHOT_TYPE_REMILIA);
    Bomb_Start(false, false, m_Player, m_NoTarget);
    M_Frames(60, m_NoTarget);
    const int32_t areas = fake_Player.hit_area_count;
    M_Frames(1, m_NoTarget);
    CHECK_EQ_INT(fake_Player.hit_area_count, areas + 1);
    Timer_Set(&fake_PlayerState.shots.fire_timer, 5);
    M_Frames(1, m_NoTarget);
    CHECK_EQ_INT(fake_Player.hit_area_count, areas + 4);
    CHECK(M_LastHitArea()->width == 800.0f);
    CHECK(M_LastHitArea()->height == 96.0f);
    M_Frames(177, m_NoTarget);
    CHECK(fake_PlayerState.options[3].state == PLAYER_OPTION_STARTING);
    M_TearDown();
}

TEST(remilias_last_word_runs_longer_and_faster)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    const BOMB_RESULT result = Bomb_Start(true, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 320);
    CHECK_EQ_INT(g_Bomb->duration, 280);
    M_Frames(59, m_NoTarget);
    CHECK(Bomb_Update(m_Player, m_NoTarget).speed_scale == 3.0f);
    CHECK(fake_Effect.reserved[M_RING_FIRST_SLOT].vm.scale_to.x == 128.0f);
    M_Frames(218, m_NoTarget);
    CHECK(fake_PlayerState.options[0].state != PLAYER_OPTION_STARTING);
    M_Frames(1, m_NoTarget);
    CHECK(fake_PlayerState.options[0].state == PLAYER_OPTION_STARTING);
    M_TearDown();
}

// Youmu

#define M_CUT_EFFECT (EFFECT_BOMB_RING + 7)

// Runs the bomb through frames updates, moving the player where it asks.
static VEC3 M_Follow(const int32_t frames, VEC3 pos)
{
    for (int32_t i = 0; i < frames; i++) {
        const BOMB_RESULT result = Bomb_Update(pos, m_NoTarget);
        if (result.moves_player) {
            pos = result.player_pos;
        }
    }
    return pos;
}

TEST(youmu_dives_cuts_up_to_the_top_and_returns)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 270);
    CHECK_EQ_INT(g_Bomb->duration, 220);
    CHECK(result.speed_scale == 0.0f);
    CHECK(result.restarts_sprite);
    CHECK(result.moves_player);
    CHECK(result.player_pos.y == m_Player.y);
    VEC3 pos = M_Follow(20, m_Player);
    CHECK(pos.y > m_Player.y && pos.y < 416.0f);
    CHECK(pos.x == m_Player.x);
    CHECK(!Bomb_Update(pos, m_NoTarget).restarts_sprite);
    pos = M_Follow(19, pos);
    CHECK(!Bomb_Update(pos, m_NoTarget).moves_player);
    CHECK(fake_Effect.spawns[0].type == EFFECT_RING_FULL);
    CHECK_EQ_INT(fake_Effect.spawns[0].color, 0xff8080ff);
    // The strike, through her at the top.
    pos = M_Follow(30, pos);
    CHECK(pos.y == 32.0f);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 2);
    const PLAYER_AREA *const strike = &fake_PlayerState.bomb_hitboxes[0];
    CHECK_EQ_INT(strike->damage, 300);
    CHECK_EQ_INT(strike->frames_left, 10);
    CHECK(strike->y == 224.0f && strike->height == 448.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 80);
    CHECK_EQ_INT(M_LastHitbox()->damage_interval, 5);
    CHECK(M_LastHitArea()->width == 96.0f);
    CHECK(fake_Effect.spawns[1].type == M_CUT_EFFECT);
    CHECK(fake_Effect.effects[1].update != nullptr);
    // The waves, 32 further out every 10 frames.
    pos = M_Follow(10, pos);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 4);
    CHECK(fake_PlayerState.bomb_hitboxes[2].x == pos.x - 32.0f);
    CHECK_EQ_INT(fake_PlayerState.bomb_hitboxes[2].damage_interval, 2);
    CHECK(M_LastHitbox()->x == pos.x + 32.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage_interval, 3);
    pos = M_Follow(20, pos);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 8);
    CHECK(M_LastHitbox()->x == pos.x + 96.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 80);
    CHECK_EQ_INT(M_LastHitbox()->frames_left, 40);
    // Back from frame 120 to 150, nearly to where she started.
    pos = M_Follow(19, pos);
    CHECK(pos.y == 32.0f);
    pos = M_Follow(29, pos);
    CHECK(pos.y > m_Player.y - 1.0f && pos.y < m_Player.y);
    CHECK(g_Bomb->speed_scale == 0.0f);
    CHECK(Bomb_Update(pos, m_NoTarget).speed_scale == 1.0f);
    M_TearDown();
}

TEST(youmus_cut_ring_opens_after_thirty_frames)
{
    M_SetUp(SHOT_TYPE_YOUMU);
    Bomb_Start(false, false, m_Player, m_NoTarget);
    M_Follow(70, m_Player);
    EFFECT *const ring = &fake_Effect.effects[1];
    CHECK(ring->update(ring));
    CHECK(ring->radius == 192.0f);
    CHECK_EQ_INT(ring->ring.segments, 0x30);
    CHECK(ring->ring.width == 3.0f);
    CHECK(ring->ring.radius_y == 0.0001f);
    Timer_Set(&ring->timer, 45);
    CHECK(ring->update(ring));
    CHECK(ring->ring.radius_y == 192.0f * 0.0625f + 0.0001f);
    CHECK(ring->ring.width == 8.0f);
    M_TearDown();
}

TEST(youmus_last_word_cuts_six_waves_harder)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    const BOMB_RESULT result = Bomb_Start(false, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 300);
    CHECK_EQ_INT(g_Bomb->duration, 250);
    VEC3 pos = M_Follow(70, m_Player);
    CHECK_EQ_INT(fake_PlayerState.bomb_hitboxes[0].damage, 500);
    CHECK_EQ_INT(fake_PlayerState.bomb_hitboxes[0].frames_left, 0);
    CHECK_EQ_INT(fake_Effect.spawns[1].color, 0xffff8080);
    pos = M_Follow(60, pos);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, 14);
    CHECK(M_LastHitbox()->x == pos.x + 192.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 40);
    pos = M_Follow(49, pos);
    CHECK(pos.y < m_Player.y && pos.y > m_Player.y - 1.0f);
    CHECK(g_Bomb->speed_scale == 0.0f);
    CHECK(Bomb_Update(pos, m_NoTarget).speed_scale == 1.0f);
    M_TearDown();
}

// Yuyuko

#define M_FLOCK_PARTS 64
#define M_SWARM_SIZE 16

static ANM_INSTR m_WaitInstrs[] = { { .opcode = 0, .time = 1000 } };
static const ANM_SCRIPT m_Wait = { m_WaitInstrs, 1, 0 };

// Gives the butterflies scripts that run through the bomb.
static void M_SetUpButterflies(void)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    for (int32_t i = 0x12; i <= 0x14; i++) {
        Anm_SetScriptEntry(PLAYER_FIRST_SCRIPT + i, &m_Wait);
    }
}

TEST(yuyuko_releases_four_flocks_of_butterflies)
{
    M_SetUpButterflies();
    const BOMB_RESULT result = Bomb_Start(true, false, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 350);
    CHECK_EQ_INT(g_Bomb->duration, 300);
    CHECK(result.speed_scale == 0.8f);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, M_FLOCK_PARTS);
    CHECK_EQ_INT(fake_Player.hit_area_count, M_FLOCK_PARTS);
    const PLAYER_AREA *const hitbox = &fake_PlayerState.bomb_hitboxes[0];
    CHECK(hitbox->radius == 24.0f);
    CHECK_EQ_INT(hitbox->damage, 50);
    CHECK_EQ_INT(hitbox->max_damage, 800);
    CHECK_EQ_INT(hitbox->frames_left, 500);
    CHECK(fake_Effect.spawns[0].type == EFFECT_SPARK);
    // They fly out 2 or 1.5 faster each frame, their areas following.
    M_Frames(10, m_NoTarget);
    CHECK(g_Bomb->parts[0].speed == 22.0f);
    CHECK(g_Bomb->parts[M_FLOCK_PARTS - 1].speed == 16.5f);
    CHECK(g_Bomb->parts[0].state == BOMB_PART_FLYING);
    CHECK(fake_PlayerState.bomb_hitboxes[5].x == g_Bomb->parts[5].pos.x);
    CHECK(fake_PlayerState.hit_areas[40].y == g_Bomb->parts[40].pos.y);
    CHECK(g_Bomb->parts[M_FLOCK_PARTS].state == BOMB_PART_FREE);
    M_TearDown();
}

TEST(yuyukos_butterflies_end_500_out)
{
    M_SetUpButterflies();
    Bomb_Start(true, false, m_Player, m_NoTarget);
    M_Frames(248, m_NoTarget);
    CHECK(g_Bomb->parts[0].state == BOMB_PART_FLYING);
    M_Frames(1, m_NoTarget);
    CHECK(g_Bomb->parts[0].state == BOMB_PART_FREE);
    CHECK(!fake_PlayerState.bomb_hitboxes[0].active);
    CHECK(!fake_PlayerState.hit_areas[0].active);
    CHECK(g_Bomb->parts[M_FLOCK_PARTS - 1].state == BOMB_PART_FLYING);
    M_TearDown();
}

TEST(yuyukos_last_word_swarms_every_twenty_frames)
{
    M_SetUpButterflies();
    const BOMB_RESULT result = Bomb_Start(true, true, m_Player, m_NoTarget);
    CHECK_EQ_INT(result.invulnerable_frames, 350);
    M_Frames(59, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, M_FLOCK_PARTS);
    M_Frames(1, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, M_FLOCK_PARTS + M_SWARM_SIZE);
    CHECK(M_LastHitbox()->radius == 64.0f);
    CHECK_EQ_INT(M_LastHitbox()->damage, 100);
    CHECK_EQ_INT(M_LastHitbox()->max_damage, 1200);
    CHECK(M_LastHitArea()->radius == 64.0f);
    const BOMB_PART *const swarm = &g_Bomb->parts[M_FLOCK_PARTS];
    CHECK(swarm->state == BOMB_PART_FLYING);
    CHECK(swarm->speed == 8.0f);
    CHECK(g_Bomb->parts[M_FLOCK_PARTS + M_SWARM_SIZE].state == BOMB_PART_FREE);
    M_Frames(20, m_NoTarget);
    CHECK_EQ_INT(
        fake_Player.bomb_hitbox_count, M_FLOCK_PARTS + 2 * M_SWARM_SIZE);
    // None from frame 200.
    M_Frames(119, m_NoTarget);
    const int32_t count = fake_Player.bomb_hitbox_count;
    M_Frames(1, m_NoTarget);
    CHECK_EQ_INT(fake_Player.bomb_hitbox_count, count);
    M_TearDown();
}

// The dissolve bomb

TEST(the_dissolve_bomb_holds_the_player_and_shields_the_bosses)
{
    M_SetUp(SHOT_TYPE_MARISA);
    ENEMY boss = { .life = 500, .flags.hit_by_shots = true };
    fake_EnemyPoolState.bosses[1] = &boss;
    Session_SetGauge(3000);
    const BOMB_RESULT result = Bomb_StartDissolve(m_Player, m_NoTarget);
    CHECK(g_Bomb->dissolve);
    CHECK_EQ_INT(g_Bomb->duration, 120);
    CHECK_EQ_INT(result.invulnerable_frames, 200);
    CHECK(result.speed_scale == 0.0f);
    CHECK(!boss.flags.hit_by_shots);
    CHECK(fake_Effect.reserved_types[4] == EFFECT_RING_TIMED);
    CHECK_EQ_INT(fake_Effect.reserved[4].vm.interp_length[ANM_INTERP_POS], 90);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_SHOCKWAVE);
    M_Frames(119, m_NoTarget);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(boss.life, 500);
    CHECK_EQ_INT(g_Session->gauge.value, 3000);
    M_TearDown();
}

TEST(the_dissolve_bomb_ends_the_last_spell_and_kills_the_bosses)
{
    M_SetUp(SHOT_TYPE_MARISA);
    ENEMY boss = { .life = 500, .flags.halted_by_bomb = true };
    fake_EnemyPoolState.bosses[0] = &boss;
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    Bomb_StartDissolve(m_Player, m_NoTarget);
    M_Frames(120, m_NoTarget);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(boss.life, 0);
    CHECK(!boss.flags.halted_by_bomb);
    CHECK(g_Session->fight.last_spell == SESSION_LAST_SPELL_NONE);
    CHECK_EQ_INT(fake_ScreenEffect.flash_count, 1);
    CHECK_EQ_INT(fake_ScreenEffect.flash_duration, 30);
    CHECK(fake_ScreenEffect.flash_color == COLOR_WHITE);
    M_TearDown();
}

TEST(the_dissolve_bomb_runs_40_frames_in_spell_card_practice)
{
    M_SetUp(SHOT_TYPE_MARISA);
    Session_SetSpellCardPractice(true);
    Bomb_StartDissolve(m_Player, m_NoTarget);
    CHECK_EQ_INT(g_Bomb->duration, 40);
    CHECK_EQ_INT(fake_Effect.reserved[4].vm.interp_length[ANM_INTERP_POS], 30);
    M_TearDown();
}
