#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th06/anm_builder.h"
#include "tests/th06/fakes/fake.h"
#include "tests/th06/th06_data.h"
#include "th06/anm.h"
#include "th06/bomb.h"
#include "th06/bullet.h"
#include "th06/buttons.h"
#include "th06/effect.h"
#include "th06/enemy.h"
#include "th06/files.h"
#include "th06/game_manager.h"
#include "th06/gui.h"
#include "th06/item.h"
#include "th06/player.h"
#include "th06/playfield.h"
#include "th06/scene.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#define M_START_X 192.0f
#define M_START_Y 384.0f
#define M_OFFSET_X 10.0f
#define M_OFFSET_Y 20.0f

// The test runs the bombs through the real player update, with the fakes of
// the modules around it.

static char *m_Directory;

// Holds or releases the buttons of mask, as a calc reads them.
static void M_SetButton(const uint16_t mask, const bool down)
{
    const uint16_t word =
        down ? g_Buttons->word | mask : g_Buttons->word & (uint16_t)~mask;
    const BUTTONS_SAMPLE held = Buttons_FromWord(word);
    Buttons_Latch(&held);
    Buttons_Update();
}

static uint32_t M_Bits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void M_AddScript(ANM_BUILDER *const builder, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(builder, id);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(builder, script, 1000, 0, nullptr, 0);
}

// Adds an orb script that waits at a stop and ends at interrupt 1.
static void M_AddOrbScript(ANM_BUILDER *const builder, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(builder, id);
    const uint32_t sprite = 0;
    const uint32_t label = 1;
    AnmBuilder_Instr(builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(builder, script, 0, 21, nullptr, 0);
    AnmBuilder_Instr(builder, script, 0, 22, &label, 1);
    AnmBuilder_Instr(builder, script, 0, 0, nullptr, 0);
}

// Adds a pillar script that sets its position offset to M_OFFSET_X,
// M_OFFSET_Y.
static void M_AddPillarScript(ANM_BUILDER *const builder, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(builder, id);
    const uint32_t sprite = 0;
    const uint32_t use_offset = 1;
    const uint32_t offset[] = { M_Bits(M_OFFSET_X), M_Bits(M_OFFSET_Y), 0 };
    AnmBuilder_Instr(builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(builder, script, 0, 25, &use_offset, 1);
    AnmBuilder_Instr(builder, script, 0, 17, offset, 3);
    AnmBuilder_Instr(builder, script, 1000, 0, nullptr, 0);
}

// Writes a player ANM file numbered from 0x400: a 16 by 16 sprite, the
// player, option, star and beam scripts, the orb scripts and the pillar
// scripts.
static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 64, 64);
    AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 0; i < 0x0c; i++) {
        M_AddScript(&builder, i);
    }
    M_AddScript(&builder, 0x80);
    M_AddScript(&builder, 0x81);
    for (int32_t i = 0x85; i < 0x89; i++) {
        M_AddOrbScript(&builder, i);
    }
    for (int32_t i = 0x89; i < 0x8d; i++) {
        M_AddPillarScript(&builder, i);
    }
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, name, bytes, size);
}

static void M_Frame(void)
{
    Chain_RunCalc();
}

// Sets the player up alive at the start position of the shot type, and
// starts the bomb.
static void M_Setup(
    const char *const case_name, const uint8_t character,
    const uint8_t shot_type)
{
    m_Directory = TestDir_Prepare(case_name);
    Th06Data_WriteArchives(m_Directory, -1);
    char *const data = TestDir_Join(m_Directory, "data");
    SDL_CreateDirectory(data);
    Mem_Free(data);
    M_WriteAnm("data/player00.anm");
    M_WriteAnm("data/player01.anm");
    CHECK(Result_Log(Th06Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_SetSeed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameManager_Reset();
    Session_Reset();
    Session_SetCharacter(character);
    Session_SetShotType(shot_type);
    Session_SetStageCleared(false);
    memset(&fake_Enemies, 0, sizeof(fake_Enemies));
    Buttons_Clear();
    Sound_Reset();
    fake_Effect = (FAKE_EFFECT) {};
    fake_Gui = (FAKE_GUI) {};
    fake_Item = (FAKE_ITEM) {};
    fake_ScreenEffect = (FAKE_SCREEN_EFFECT) {};
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
    M_Frame();
    g_Player.state.value = PLAYER_ALIVE;
    fake_Effect.spawn_count = 0;
}

static void M_StartBomb(void)
{
    Session_SetBombs(3);
    M_SetButton(BUTTONS_MASK_bomb, true);
    M_Frame();
    M_SetButton(BUTTONS_MASK_bomb, false);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th06Data_Unmount();
    Mem_Free(m_Directory);
}

// Runs frames up to the one in which the bomb runs its frame `frame`.
static void M_RunTo(const int32_t frame)
{
    while (g_Bomb->timer.current <= frame) {
        M_Frame();
    }
}

// Deals the damage of the box of orb 1 to an enemy at its center times
// times.
static void M_HitOrb(const int32_t times)
{
    const VEC3 pos = g_Bomb->damage_boxes[1].pos;
    for (int32_t i = 0; i < times; i++) {
        int32_t hits;
        Bomb_DamageEnemy(pos, pos, &hits);
    }
}

// Mirrors the steering of an orb to aim.
static void M_Steer(BOMB_PART *const orb, const VEC3 aim)
{
    float x = aim.x - orb->pos.x;
    float y = aim.y - orb->pos.y;
    float len = sqrtf(x * x + y * y) / (orb->speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = sqrtf(x * x + y * y);
    orb->speed = len > 10.0f ? 10.0f : len;
    if (orb->speed < 1.0f) {
        orb->speed = 1.0f;
    }
    orb->velocity.x = x * orb->speed / len;
    orb->velocity.y = y * orb->speed / len;
    orb->pos.x += orb->velocity.x;
    orb->pos.y += orb->velocity.y;
}

static bool M_SameShake(
    const FAKE_SHAKE *const shake, const int32_t duration, const int32_t from,
    const int32_t to)
{
    return shake->duration == duration && shake->from == from
        && shake->to == to;
}

// Reimu A

TEST(the_orbs_bomb_starts_with_its_name_and_a_clear_area)
{
    M_Setup("reimu_a_start", 0, 0);
    M_StartBomb();
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(fake_Gui.bomb_name_sprite, 0x4a1);
    CHECK_EQ_STR(fake_Gui.bomb_name, "霊符「夢想封印」");
    CHECK_EQ_INT(g_Bomb->duration, 300);
    CHECK_EQ_INT(g_Player.state.value, PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player.state.timer.current, 359);
    CHECK_EQ_INT(fake_Item.collect_all_count, 1);
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_SHOCKWAVE);
    CHECK_EQ_INT(
        fake_Effect.spawns[0].color, COLOR_ARGB(0xff, 0x40, 0x40, 0xff));
    const BOMB_CLEAR_AREA area = g_Bomb->clear_areas[8];
    CHECK(area.x == M_START_X && area.y == M_START_Y);
    CHECK(area.width == 256.0f && area.height == 256.0f);
    CHECK_EQ_INT(g_Bomb->timer.current, 1);
    M_Teardown();
}

TEST(an_orb_queues_its_sound_as_it_launches_and_as_it_bursts)
{
    M_Setup("reimu_a_sound", 0, 0);
    M_StartBomb();
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_RunTo(80);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_GUN);
    Sound_Reset();
    M_HitOrb(13);
    M_Frame();
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_SHOT_0_LOUD);
    M_Teardown();
}

TEST(the_orbs_launch_every_16_frames_into_parts_1_to_7)
{
    M_Setup("reimu_a_launch", 0, 0);
    M_StartBomb();
    M_RunTo(79);
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        CHECK_EQ_INT(g_Bomb->parts[i].state, 0);
    }
    M_RunTo(80);
    CHECK_EQ_INT(g_Bomb->parts[1].state, 1);
    CHECK_EQ_INT(g_Bomb->parts[2].state, 0);
    M_RunTo(176);
    CHECK_EQ_INT(g_Bomb->parts[0].state, 0);
    for (int32_t i = 1; i < BOMB_PART_COUNT; i++) {
        CHECK_EQ_INT(g_Bomb->parts[i].state, 1);
    }
    M_Teardown();
}

TEST(an_orb_launches_at_a_random_angle_and_steers_at_once)
{
    M_Setup("reimu_a_angle", 0, 0);
    M_StartBomb();
    M_RunTo(79);
    RANDOM rng = *g_Random;
    M_RunTo(80);
    const float angle = RandomReference_F32(&rng) * 6.2831855f - 3.1415927f;
    BOMB_PART expected = {
        .state = 1,
        .speed = 4.0f,
        .pos = g_Player.pos,
        .velocity = {
            X87_Cos(angle) * 4.0f,
            X87_Sin(angle) * 4.0f,
            0.0f,
        },
    };
    M_Steer(&expected, g_Player.pos);
    const BOMB_PART *const orb = &g_Bomb->parts[1];
    CHECK(orb->speed == expected.speed);
    CHECK(orb->velocity.x == expected.velocity.x);
    CHECK(orb->velocity.y == expected.velocity.y);
    CHECK(orb->pos.x == expected.pos.x && orb->pos.y == expected.pos.y);
    CHECK_EQ_INT(g_Bomb->vms[4].script_index, 0x485);
    CHECK_EQ_INT(g_Bomb->vms[7].script_index, 0x488);
    M_Teardown();
}

TEST(an_orb_homes_to_the_target_and_carries_its_boxes)
{
    M_Setup("reimu_a_home", 0, 0);
    M_StartBomb();
    M_RunTo(80);
    BOMB_PART expected = g_Bomb->parts[1];
    const VEC3 start = expected.pos;
    const VEC3 target = { 100.0f, 100.0f, 0.0f };
    g_Player.homing_target = target;
    M_Frame();
    M_Steer(&expected, target);
    const BOMB_PART *const orb = &g_Bomb->parts[1];
    CHECK(orb->velocity.x == expected.velocity.x);
    CHECK(orb->velocity.y == expected.velocity.y);
    CHECK(orb->pos.x == expected.pos.x && orb->pos.y == expected.pos.y);
    const BOMB_DAMAGE_BOX *const hit = &g_Bomb->damage_boxes[1];
    CHECK(hit->pos.x == start.x && hit->pos.y == start.y);
    CHECK(hit->size.x == 48.0f && hit->size.y == 48.0f);
    CHECK_EQ_INT(hit->damage, 8);
    const BOMB_CLEAR_AREA area = g_Bomb->clear_areas[1];
    CHECK(area.x == start.x && area.width == 48.0f);
    M_Teardown();
}

TEST(a_damage_box_deals_its_damage_to_an_enemy_that_it_touches)
{
    M_Setup("reimu_a_damage", 0, 0);
    M_StartBomb();
    M_RunTo(80);
    const VEC3 pos = g_Bomb->damage_boxes[1].pos;
    const VEC3 edge = { pos.x + 24.0f, pos.y, 0.0f };
    const VEC3 past = { pos.x + 25.0f, pos.y, 0.0f };
    int32_t hits;
    CHECK_EQ_INT(Bomb_DamageEnemy(edge, past, &hits), 8);
    CHECK_EQ_INT(hits, 1);
    CHECK_EQ_INT(g_Bomb->damage_boxes[1].damage_dealt, 8);
    CHECK_EQ_INT(Bomb_DamageEnemy(past, past, &hits), 0);
    CHECK_EQ_INT(hits, 0);
    Bomb_ClearAreas();
    CHECK_EQ_INT(Bomb_DamageEnemy(pos, pos, &hits), 0);
    CHECK_EQ_INT(hits, 0);
    M_Teardown();
}

TEST(clearing_the_areas_keeps_their_places)
{
    M_Setup("reimu_a_clear", 0, 0);
    M_StartBomb();
    M_RunTo(80);
    const float x = g_Bomb->clear_areas[1].x;
    Bomb_ClearAreas();
    CHECK(g_Bomb->damage_boxes[1].size.x == 0.0f);
    CHECK(g_Bomb->damage_boxes[1].size.y == 48.0f);
    CHECK(g_Bomb->clear_areas[1].width == 0.0f);
    CHECK(g_Bomb->clear_areas[1].x == x);
    CHECK(g_Bomb->clear_areas[1].height == 48.0f);
    M_Teardown();
}

TEST(an_orb_bursts_after_100_damage)
{
    M_Setup("reimu_a_burst", 0, 0);
    M_StartBomb();
    M_RunTo(80);
    M_HitOrb(12);
    CHECK_EQ_INT(g_Bomb->damage_boxes[1].damage_dealt, 96);
    M_Frame();
    CHECK_EQ_INT(g_Bomb->parts[1].state, 1);
    const VEC3 pos = g_Bomb->parts[1].pos;
    M_HitOrb(1);
    fake_Effect.spawn_count = 0;
    M_Frame();
    CHECK_EQ_INT(g_Bomb->parts[1].state, 2);
    const BOMB_DAMAGE_BOX *const hit = &g_Bomb->damage_boxes[1];
    CHECK(hit->size.x == 256.0f && hit->size.y == 256.0f);
    CHECK_EQ_INT(hit->damage, 200);
    CHECK(g_Bomb->clear_areas[1].width == 256.0f);
    CHECK(g_Bomb->clear_areas[1].x == pos.x);
    CHECK_EQ_INT(fake_Effect.spawn_count, 2);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_PARTICLE + 2);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 8);
    CHECK(fake_Effect.spawns[0].pos.x == pos.x);
    CHECK_EQ_INT(fake_Effect.spawns[1].type, EFFECT_SHOCKWAVE);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 1);
    CHECK(M_SameShake(&fake_ScreenEffect.shakes[0], 16, 8, 0));
    CHECK(g_Bomb->vms[4].pc < 0);
    CHECK(g_Bomb->vms[7].pc < 0);
    M_Teardown();
}

TEST(a_burst_orb_stops_hitting_and_frees_its_part_at_30)
{
    M_Setup("reimu_a_free", 0, 0);
    M_StartBomb();
    M_RunTo(80);
    M_HitOrb(13);
    M_Frame();
    M_Frame();
    CHECK_EQ_INT(g_Bomb->parts[1].state, 3);
    CHECK(g_Bomb->damage_boxes[1].size.x == 0.0f);
    CHECK(g_Bomb->clear_areas[1].width == 0.0f);
    for (int32_t i = 0; i < 26; i++) {
        M_Frame();
    }
    CHECK_EQ_INT(g_Bomb->parts[1].state, 29);
    M_Frame();
    CHECK_EQ_INT(g_Bomb->parts[1].state, 0);
    M_Teardown();
}

TEST(the_orbs_burst_in_the_last_30_frames)
{
    M_Setup("reimu_a_last", 0, 0);
    M_StartBomb();
    M_RunTo(269);
    CHECK_EQ_INT(g_Bomb->parts[7].state, 1);
    M_RunTo(270);
    for (int32_t i = 1; i < BOMB_PART_COUNT; i++) {
        CHECK_EQ_INT(g_Bomb->parts[i].state, 2);
    }
    M_Teardown();
}

TEST(the_orbs_bomb_ends_after_300_frames)
{
    M_Setup("reimu_a_end", 0, 0);
    M_StartBomb();
    M_RunTo(299);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(fake_Gui.bomb_name_ends, 0);
    M_Frame();
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(fake_Gui.bomb_name_ends, 1);
    CHECK_EQ_INT(g_Player.state.value, PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player.state.timer.current, 59);
    M_Teardown();
}

// Reimu B

TEST(the_pillars_bomb_starts_through_the_player)
{
    M_Setup("reimu_b_start", 0, 1);
    g_Player.pos = (VEC3) { 100.0f, 300.0f, 0.49f };
    M_StartBomb();
    CHECK_EQ_INT(fake_Gui.bomb_name_sprite, 0x4a3);
    CHECK_EQ_STR(fake_Gui.bomb_name, "夢符「封魔陣」");
    CHECK_EQ_INT(g_Bomb->duration, 140);
    CHECK_EQ_INT(g_Player.state.timer.current, 199);
    CHECK_EQ_INT(fake_Item.collect_all_count, 1);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 1);
    CHECK(M_SameShake(&fake_ScreenEffect.shakes[0], 60, 2, 6));
    const BOMB_PART *const parts = g_Bomb->parts;
    CHECK(parts[0].pos.x == 100.0f && parts[0].pos.y == 224.0f);
    CHECK(parts[0].pos.z == 0.42f);
    CHECK(parts[1].pos.x == 192.0f && parts[1].pos.y == 300.0f);
    CHECK(parts[3].pos.z == 0.405f);
    CHECK_EQ_INT(g_Bomb->vms[3].script_index, 0x48c);
    CHECK(g_Bomb->clear_areas[0].width == 0.0f);
    CHECK(g_Bomb->damage_boxes[0].size.x == 0.0f);
    M_Teardown();
}

TEST(the_bombs_of_reimu_b_and_marisa_queue_their_sounds_as_they_start)
{
    const SOUND sounds[] = { SOUND_POWER_1, SOUND_POWER_1, SOUND_SPARK };
    for (int32_t i = 0; i < 3; i++) {
        M_Setup("start_sound", (i + 1) / 2, (i + 1) % 2);
        M_StartBomb();
        CHECK_EQ_INT(g_SoundEvents->queue[0], sounds[i]);
        M_Teardown();
    }
}

TEST(the_pillars_set_their_boxes_on_odd_frames)
{
    M_Setup("reimu_b_odd", 0, 1);
    g_Player.pos = (VEC3) { 100.0f, 300.0f, 0.49f };
    M_StartBomb();
    M_Frame();
    const BOMB_CLEAR_AREA *const areas = g_Bomb->clear_areas;
    const BOMB_DAMAGE_BOX *const hits = g_Bomb->damage_boxes;
    CHECK(areas[0].x == 100.0f + M_OFFSET_X);
    CHECK(areas[0].y == 224.0f + M_OFFSET_Y);
    CHECK(areas[0].width == 62.0f && areas[0].height == 448.0f);
    CHECK(areas[1].x == 192.0f + M_OFFSET_X);
    CHECK(areas[1].width == 384.0f && areas[1].height == 62.0f);
    CHECK(hits[0].pos.x == 100.0f + M_OFFSET_X);
    CHECK(hits[0].pos.y == 224.0f + M_OFFSET_Y);
    CHECK(hits[0].size.x == 62.0f && hits[0].size.y == 448.0f);
    CHECK_EQ_INT(hits[0].damage, 8);
    M_Frame();
    CHECK(hits[0].size.x == 0.0f);
    CHECK(areas[0].width == 62.0f);
    CHECK(areas[0].x == 100.0f + M_OFFSET_X);
    M_Teardown();
}

TEST(the_pillars_shake_the_screen_again_at_frame_60)
{
    M_Setup("reimu_b_shake", 0, 1);
    M_StartBomb();
    M_RunTo(59);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 1);
    M_RunTo(60);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 2);
    CHECK(M_SameShake(&fake_ScreenEffect.shakes[1], 80, 20, 0));
    M_RunTo(139);
    CHECK(g_Bomb->running);
    M_Frame();
    CHECK(!g_Bomb->running);
    M_Teardown();
}

// Marisa A

TEST(the_stars_bomb_sends_eight_stars_out)
{
    M_Setup("marisa_a_start", 1, 0);
    M_StartBomb();
    CHECK_EQ_INT(fake_Gui.bomb_name_sprite, 0x4a3);
    CHECK_EQ_STR(fake_Gui.bomb_name, "魔符「スターダストレヴァリエ」");
    CHECK_EQ_INT(g_Bomb->duration, 250);
    CHECK_EQ_INT(g_Player.state.timer.current, 299);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 1);
    CHECK(M_SameShake(&fake_ScreenEffect.shakes[0], 120, 4, 1));
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        const BOMB_PART *const star = &g_Bomb->parts[i];
        const float angle = (float)i * 6.2831855f / 8.0f;
        CHECK(star->velocity.x == X87_Cos(angle) * 2.0f);
        CHECK(star->velocity.y == X87_Sin(angle) * 2.0f);
        CHECK(star->pos.x == M_START_X && star->pos.y == M_START_Y);
        CHECK_EQ_INT(g_Bomb->vms[i].script_index, 0x405 + i % 3);
    }
    M_Teardown();
}

TEST(the_stars_set_their_boxes_two_frames_in_three)
{
    M_Setup("marisa_a_boxes", 1, 0);
    M_StartBomb();
    M_Frame();
    const BOMB_PART *const star = &g_Bomb->parts[2];
    CHECK(star->pos.x == M_START_X + star->velocity.x);
    CHECK(star->pos.y == M_START_Y + star->velocity.y);
    const BOMB_DAMAGE_BOX *const hit = &g_Bomb->damage_boxes[2];
    CHECK(hit->pos.x == star->pos.x && hit->pos.y == star->pos.y);
    CHECK(hit->size.x == 128.0f && hit->size.y == 128.0f);
    CHECK_EQ_INT(hit->damage, 8);
    CHECK(g_Bomb->clear_areas[2].x == star->pos.x);
    CHECK(g_Bomb->clear_areas[2].width == 128.0f);
    M_Frame();
    CHECK(hit->size.x == 128.0f);
    M_Frame();
    CHECK(hit->size.x == 0.0f);
    CHECK(g_Bomb->clear_areas[2].width == 0.0f);
    M_Teardown();
}

// Marisa B

TEST(the_beam_bomb_slows_the_player)
{
    M_Setup("marisa_b_start", 1, 1);
    M_StartBomb();
    CHECK_EQ_INT(fake_Gui.bomb_name_sprite, 0x4a1);
    CHECK_EQ_STR(fake_Gui.bomb_name, "恋符「マスタースパーク」");
    CHECK_EQ_INT(g_Bomb->duration, 300);
    CHECK_EQ_INT(g_Player.state.timer.current, 359);
    CHECK_EQ_INT(g_Bomb->vms[0].script_index, 0x408);
    CHECK_EQ_INT(g_Bomb->vms[3].script_index, 0x40b);
    CHECK(g_Player.move.speed_scale_x == 0.3f);
    CHECK(g_Player.move.speed_scale_y == 0.3f);
    M_SetButton(BUTTONS_MASK_right, true);
    M_Frame();
    CHECK(g_Player.pos.x == M_START_X + 5.0f * 0.3f);
    M_Teardown();
}

TEST(the_beam_sets_its_box_three_frames_in_four)
{
    M_Setup("marisa_b_boxes", 1, 1);
    M_StartBomb();
    M_Frame();
    const BOMB_CLEAR_AREA area = g_Bomb->clear_areas[0];
    CHECK(area.x == 192.0f && area.y == M_START_Y / 2.0f);
    CHECK(area.width == 384.0f && area.height == M_START_Y);
    const BOMB_DAMAGE_BOX *const hit = &g_Bomb->damage_boxes[0];
    CHECK(hit->pos.x == 192.0f && hit->pos.y == M_START_Y / 2.0f);
    CHECK(hit->size.x == 384.0f && hit->size.y == M_START_Y);
    CHECK_EQ_INT(hit->damage, 12);
    M_RunTo(3);
    CHECK(hit->size.x == 384.0f);
    M_RunTo(4);
    CHECK(hit->size.x == 0.0f);
    M_Teardown();
}

TEST(the_beam_shakes_the_screen_at_frames_60_and_120)
{
    M_Setup("marisa_b_shake", 1, 1);
    M_StartBomb();
    M_RunTo(59);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 0);
    M_RunTo(60);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 1);
    CHECK(M_SameShake(&fake_ScreenEffect.shakes[0], 60, 1, 7));
    M_RunTo(120);
    CHECK_EQ_INT(fake_ScreenEffect.shake_count, 2);
    CHECK(M_SameShake(&fake_ScreenEffect.shakes[1], 200, 24, 0));
    M_Teardown();
}

TEST(the_end_of_the_beam_restores_the_speed)
{
    M_Setup("marisa_b_end", 1, 1);
    M_StartBomb();
    M_RunTo(299);
    CHECK(g_Player.move.speed_scale_x == 0.3f);
    M_Frame();
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(fake_Gui.bomb_name_ends, 1);
    CHECK(g_Player.move.speed_scale_x == 1.0f);
    CHECK(g_Player.move.speed_scale_y == 1.0f);
    M_Teardown();
}

// Draws the bomb of each shot type in its frame `frames[shot]`, then in
// the next one, and checks the quads, the dim and the interpolation.
TEST(bomb_drawing_records_each_shot_type_and_the_original_dim)
{
    const int32_t frames[4] = { 81, 30, 30, 30 };
    const int32_t counts[4] = { 5, 5, 25, 5 };
    const int32_t alphas[4] = { 176, 88, 88, 88 };
    for (int32_t shot = 0; shot < 4; shot++) {
        M_Setup("bomb_draw", (uint8_t)(shot / 2), (uint8_t)(shot % 2));
        CHECK(IS_OK(Anm_LoadEmptyTexture(5, 64, 64, ANM_TEXTURE_RGBA8)));
        M_StartBomb();
        M_RunTo(frames[shot] - 1);
        Playfield_ResetArea();
        GfxRecorder_Start();
        RANDOM before = *g_Random;
        Gfx_BeginTick((GFX_COLOR) {});
        Bomb_Draw(g_Player.pos);
        Gfx_EndTick();
        CHECK_EQ_INT(g_Random->seed, before.seed);
        CHECK_EQ_INT(g_Random->generated, before.generated);
        CHECK_EQ_INT(GfxRecorder_QuadCount(), counts[shot]);
        CHECK_EQ_INT(
            GfxRecorder_Quad(0)->vertices[0].color.alpha, alphas[shot]);
        if (shot == 0) {
            const ANM_VM *const vm = &g_Bomb->vms[4];
            const VEC3 pos = g_Bomb->parts[1].pos;
            CHECK(vm->pos.x == pos.x + vm->pos_offset.x + g_Playfield->area.x);
            CHECK(vm->pos.y == pos.y + vm->pos_offset.y + g_Playfield->area.y);
        }
        float drawn[4];
        for (int32_t i = 1; i < 4; i++) {
            drawn[i] = GfxRecorder_Quad(i)->vertices[0].position.x;
        }
        M_Frame();
        before = *g_Random;
        Gfx_BeginTick((GFX_COLOR) {});
        Bomb_Draw(g_Player.pos);
        Gfx_EndTick();
        CHECK_EQ_INT(g_Random->seed, before.seed);
        CHECK_EQ_INT(g_Random->generated, before.generated);
        for (int32_t i = 1; i < 4; i++) {
            CHECK(GfxRecorder_Blend(0.0f, i)[0].position.x == drawn[i]);
        }
        GfxRecorder_Stop();
        M_Teardown();
    }
}
