#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/bomb.h"
#include "th07/buttons.h"
#include "th07/effect.h"
#include "th07/enemy.h"
#include "th07/files.h"
#include "th07/game_manager.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/replay.h"
#include "th07/scene.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <SDL3/SDL.h>
#include <string.h>

#define M_START_X 192.0f
#define M_START_Y 384.0f
#define M_BOMB 0x2
#define M_OFFSET_X 10.0f
#define M_OFFSET_Y 20.0f
#define M_SPRITE_SIZE 16.0f
#define M_AURA_SCALE_X 2.0f
#define M_AURA_SCALE_Y 3.0f
#define M_REIMU_A 0
#define M_REIMU_B 1
#define M_MARISA_A 2
#define M_MARISA_B 3
#define M_SAKUYA_A 4
#define M_SAKUYA_B 5

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;

// Starts each reserved effect as the aura's script does.
static void M_StartAura(EFFECT *const effect)
{
    effect->vm.scale_x = M_AURA_SCALE_X;
    effect->vm.scale_y = M_AURA_SCALE_Y;
    effect->vm.rotation_speed.z = 0.5f;
}

static uint32_t M_Bits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void M_AddScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, 20, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

// Adds an orb script that waits at a stop and ends at interrupt 1.
static void M_AddOrbScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t sprite = 0;
    const uint32_t label = 1;
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, 20, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, script, 21, 0, 0, &label, 1);
    AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

// Adds a script that sets its position offset to M_OFFSET_X, M_OFFSET_Y.
static void M_AddOffsetScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t sprite = 0;
    const uint32_t use_offset = 1;
    const uint32_t offset[] = { M_Bits(M_OFFSET_X), M_Bits(M_OFFSET_Y), 0 };
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, 24, 0, 0, &use_offset, 1);
    AnmBuilder_Instr(anm, script, 6, 0, 0, offset, 3);
    AnmBuilder_Instr(anm, script, 20, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

// Writes the player ANM file of character, numbered from 0x400: the
// player, option and shot scripts, then the scripts of its bombs, each
// showing a 16 by 16 sprite.
static void M_WriteAnm(const int32_t character)
{
    static const int32_t scripts[] = { 0, 1, 2, 3, 4, 0x40, 0x80, 0x81 };
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, M_SPRITE_SIZE, M_SPRITE_SIZE);
    for (size_t i = 0; i < ARRAY_SIZE(scripts); i++) {
        M_AddScript(anm, scripts[i]);
    }
    if (character == 0) {
        for (int32_t i = 0x85; i < 0x89; i++) {
            M_AddOrbScript(anm, i);
        }
        for (int32_t i = 0x89; i < 0x90; i++) {
            M_AddOffsetScript(anm, i);
        }
    } else {
        for (int32_t i = 0x05; i < 0x0f; i++) {
            M_AddScript(anm, i);
        }
        M_AddScript(anm, 0x60);
    }
    char *const name = Str_Format("data/player0%d.anm", character);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
    Mem_Free(name);
}

static void M_WriteSht(const char *const name)
{
    static const TH07_SHT_SHOT shot = {
        .interval = 4,
        .size_x = 12.0f,
        .size_y = 12.0f,
        .angle = -MATH_HALF_PI,
        .speed = 10.0f,
        .damage = 10,
        .kind = SHOT_KIND_PLAIN,
        .script = 0x440,
        .sound = -1,
        .fire = SHOT_FIRE_PLAIN,
    };
    static const TH07_SHT_TABLE table = { 999, 1, &shot };
    static const TH07_SHT sht = {
        .bombs = 3.0f,
        .bomb_window = 8,
        .floats = { 3.0f, 24.0f, 8.0f, 32.0f, 0.25f, 128.0f, 4.0f, 2.0f,
                    2.828427f, 1.4142135f, },
        .table_count = 1,
        .tables = &table,
    };
    size_t size;
    uint8_t *const bytes = Th07Data_BuildSht(&sht, &size);
    Th07Data_WriteFile(m_Directory, name, bytes, size);
    Mem_Free(bytes);
}

static void M_Reset(void)
{
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&fake_ScreenEffect, 0, sizeof(fake_ScreenEffect));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    Session_SetStageCleared(false);
    fake_Effect.on_spawn_reserved = M_StartAura;
    for (int32_t i = 0; i < EFFECT_RESERVED_COUNT; i++) {
        fake_Effect.reserved_types[i] = (EFFECT_TYPE)-1;
    }
    Sound_Reset();
}

// Hits an enemy at at, a point in damage box i, until the box has dealt
// damage.
static void M_HitBox(const int32_t i, const VEC3 at, const int32_t damage)
{
    CHECK(g_Bomb->damage_boxes[i].damage > 0);
    while (g_Bomb->damage_boxes[i].damage_dealt < damage) {
        int32_t hits;
        Bomb_DamageEnemy(at, at, &hits);
    }
}

// Sets the player of shot index shot up alive at the start position, past
// its first update.
static void M_SetUp(const char *const case_name, const uint8_t shot)
{
    static const char *const names[] = {
        "data/ply00a.sht", "data/ply00b.sht", "data/ply01a.sht",
        "data/ply01b.sht", "data/ply02a.sht", "data/ply02b.sht",
    };
    static const char *const focused[] = {
        "data/ply00as.sht", "data/ply00bs.sht", "data/ply01as.sht",
        "data/ply01bs.sht", "data/ply02as.sht", "data/ply02bs.sht",
    };
    GfxRecorder_Start();
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    CHECK(SDL_CreateDirectory(data));
    Mem_Free(data);
    M_WriteSht(names[shot]);
    M_WriteSht(focused[shot]);
    M_WriteAnm(shot / 2);
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_SetSeed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameManager_Reset();
    Session_Reset();
    Session_SetCharacter(shot / 2);
    Session_SetShotType(shot % 2);
    Session_SetShotIndex(shot);
    SESSION session = *g_Session;
    session.cherry.offset = 1000;
    session.cherry.value = 1000 + 100000;
    session.cherry.max = 1000 + 200000;
    Session_Restore(&session);
    Session_SetLives(2.0f);
    Session_SetBombs(3.0f);
    memset(&fake_Enemies, 0, sizeof(fake_Enemies));
    Ascii_SetSummaryInterrupt(0);
    Buttons_Clear();
    Buttons_ClearPlay();
    GameTime_Resume();
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
    Chain_RunCalc();
    g_Player.state.value = PLAYER_ALIVE;
    g_Player.state.respawn_clear_frames = 0;
    M_Reset();
}

static void M_TearDown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th07Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Frame(void)
{
    Chain_RunCalc();
}

// Starts the bomb, focused or not, at pos.
static void M_StartBombAt(const bool focused, const VEC3 pos)
{
    g_Player.pos = pos;
    g_Player.move.focused = focused;
    Buttons_Play(M_BOMB);
    M_Frame();
    Buttons_Play(0);
}

static void M_StartBomb(const bool focused)
{
    M_StartBombAt(focused, (VEC3) { M_START_X, M_START_Y, 0.0f });
}

// Runs frames up to the one in which the bomb runs its frame `frame`.
static void M_RunTo(const int32_t frame)
{
    while (g_Bomb->running && g_Bomb->timer.current <= frame) {
        M_Frame();
    }
}

static bool M_SameShake(
    const FAKE_SCREEN_CALL *const shake, const int32_t duration,
    const int32_t from, const int32_t to)
{
    return shake->duration == duration && shake->from == from
        && shake->to == to;
}

// Returns the clear area at x, y with radius, or nullptr.
static const BOMB_CLEAR_AREA *M_FindCircle(
    const float x, const float y, const float radius)
{
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[i];
        if (area->x == x && area->y == y && area->radius == radius) {
            return area;
        }
    }
    return nullptr;
}

static int32_t M_CountAreas(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[i];
        count += area->width != 0.0f || area->radius != 0.0f;
    }
    return count;
}

// The start, the end and the drain

typedef struct {
    uint8_t shot;
    bool focused;
    int32_t sprite;
    const char *name;
    int32_t duration;
    int32_t state_frames;
    float speed_scale;
    int32_t drain; // on Normal with 100000 cherry
} M_BOMB_CASE;

static const M_BOMB_CASE m_Bombs[] = {
    { M_REIMU_A, false, 0x4a1, "霊符「夢想封印　散」", 140, 200, 1.0f, 140 },
    { M_REIMU_A, true, 0x4a1, "霊符「夢想封印　集」", 300, 360, 0.6f, 70 },
    { M_REIMU_B, false, 0x4a1, "夢符「封魔陣」", 140, 200, 1.0f, 120 },
    { M_REIMU_B, true, 0x4a1, "夢符「二重結界」", 190, 250, 0.4f, 80 },
    {
        M_MARISA_A,
        false,
        0x4a3,
        "魔符「スターダストレヴァリエ」",
        200,
        250,
        1.0f,
        150,
    },
    { M_MARISA_A, true, 0x4a2, "魔符「ミルキーウェイ」", 260, 310, 0.4f, 120 },
    {
        M_MARISA_B,
        false,
        0x4a1,
        "恋符「ノンディレクショナルレーザー」",
        300,
        300,
        0.4f,
        110,
    },
    {
        M_MARISA_B,
        true,
        0x4a2,
        "恋符「マスタースパーク」",
        340,
        390,
        0.2f,
        120,
    },
    {
        M_SAKUYA_A,
        false,
        0x4a1,
        "幻符「インディスクリミネイト」",
        160,
        210,
        1.0f,
        170,
    },
    { M_SAKUYA_A, true, 0x4a1, "幻符「殺人ドール」", 250, 290, 0.3f, 110 },
    {
        M_SAKUYA_B,
        false,
        0x4a3,
        "時符「パーフェクトスクウェア」",
        160,
        260,
        2.0f,
        160,
    },
    {
        M_SAKUYA_B,
        true,
        0x4a3,
        "時符「プライベートスクウェア」",
        300,
        420,
        1.5f,
        90,
    },
};

TEST(each_bomb_starts_with_its_name_items_drain_and_state_timer)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Bombs); i++) {
        const M_BOMB_CASE *const bomb = &m_Bombs[i];
        M_SetUp("start", bomb->shot);
        M_StartBomb(bomb->focused);
        CHECK(g_Bomb->running);
        CHECK_EQ_INT(fake_Gui.bomb_name_sprite, bomb->sprite);
        CHECK_EQ_STR(fake_Gui.bomb_name, bomb->name);
        CHECK_EQ_INT(fake_Item.collect_all_count, 1);
        CHECK_EQ_INT(g_Bomb->duration, bomb->duration);
        CHECK_EQ_INT(g_Bomb->drain, bomb->drain);
        CHECK_EQ_INT(g_Player.state.value, PLAYER_INVULNERABLE);
        CHECK_EQ_INT(g_Player.state.timer.current, bomb->state_frames - 1);
        CHECK(g_Player.move.speed_scale_x == bomb->speed_scale);
        CHECK(g_Player.move.speed_scale_y == bomb->speed_scale);
        CHECK_EQ_INT(g_Bomb->timer.current, 1);
        M_TearDown();
    }
}

TEST(the_bomb_banner_uses_the_translated_name)
{
    M_SetUp("translated_name", M_REIMU_B);
    const char *const original = g_Strings[STRING_BOMB_REIMU_B_FOCUSED];
    g_Strings[STRING_BOMB_REIMU_B_FOCUSED] = "Dream Sign \"Duplex Barrier\"";
    M_StartBomb(true);
    CHECK_EQ_STR(fake_Gui.bomb_name, "Dream Sign \"Duplex Barrier\"");
    g_Strings[STRING_BOMB_REIMU_B_FOCUSED] = original;
    M_TearDown();
}

TEST(each_bomb_ends_after_its_duration_and_restores_the_speed)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Bombs); i++) {
        const M_BOMB_CASE *const bomb = &m_Bombs[i];
        M_SetUp("end", bomb->shot);
        M_StartBomb(bomb->focused);
        M_RunTo(bomb->duration - 1);
        CHECK(g_Bomb->running);
        CHECK_EQ_INT(fake_Gui.bomb_name_ends, 0);
        M_Frame();
        CHECK(!g_Bomb->running);
        CHECK_EQ_INT(fake_Gui.bomb_name_ends, 1);
        CHECK(g_Player.move.speed_scale_x == 1.0f);
        CHECK(g_Player.move.speed_scale_y == 1.0f);
        M_TearDown();
    }
}

TEST(the_drain_divides_by_difficulty_and_duration_in_tens)
{
    // Reimu A: 0.2 of the cherry, at least 4000, over 140 frames.
    static const struct {
        int32_t difficulty;
        int32_t cherry;
        int32_t drain;
    } cases[] = {
        { 0, 100000, 140 }, { 1, 100000, 140 }, { 2, 100000, 70 },
        { 3, 100000, 30 },  { 4, 100000, 40 },  { 5, 100000, 40 },
        { 0, 1000, 20 },    { 0, 0, 20 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        M_SetUp("drain", M_REIMU_A);
        Session_SetDifficulty(cases[i].difficulty);
        SESSION session = *g_Session;
        session.cherry.value = 1000 + cases[i].cherry;
        Session_Restore(&session);
        M_StartBomb(false);
        CHECK_EQ_INT(g_Bomb->drain, cases[i].drain);
        M_TearDown();
    }
}

TEST(a_running_bomb_drains_the_cherry_on_the_frames_its_timer_ticks)
{
    M_SetUp("drain_frames", M_REIMU_A);
    SESSION session = *g_Session;
    session.cherry.value = 101000;
    Session_Restore(&session);
    M_StartBomb(false);
    CHECK_EQ_INT(g_Session->cherry.value, 101000);
    GameTime_SlowDown(0.5f);
    int32_t ticks = 0;
    for (int32_t i = 0; i < 4; i++) {
        const int32_t cherry = g_Session->cherry.value;
        const bool ticked = Timer_HasTicked(&g_Bomb->timer);
        M_Frame();
        CHECK_EQ_INT(g_Session->cherry.value, ticked ? cherry - 140 : cherry);
        ticks += ticked ? 1 : 0;
    }
    CHECK(ticks > 0 && ticks < 4);
    M_TearDown();
}

TEST(the_bomb_aura_becomes_a_shrinking_spell_circle)
{
    M_SetUp("aura", M_REIMU_A);
    EFFECT old = { .active = true };
    g_Player.effects.bomb_aura = &old;
    M_StartBomb(false);
    CHECK(!old.active);
    CHECK_EQ_INT(fake_Effect.reserved_types[0], EFFECT_SPELL_CIRCLE);
    CHECK(g_Player.effects.bomb_aura == &fake_Effect.reserved[0]);
    const ANM_VM *const vm = &fake_Effect.reserved[0].vm;
    CHECK_EQ_INT(vm->interp_time[ANM_INTERP_SCALE].current, 0);
    CHECK_EQ_INT(vm->interp_length[ANM_INTERP_SCALE], 200);
    CHECK_EQ_INT(vm->interp_ease[ANM_INTERP_SCALE], ANM_EASE_LINEAR);
    CHECK(vm->scale_from.x == M_AURA_SCALE_X);
    CHECK(vm->scale_from.y == M_AURA_SCALE_Y);
    CHECK(vm->scale_to.x == 0.0625f && vm->scale_to.y == 0.0625f);
    CHECK_EQ_INT(vm->int_vars[0], 200);
    CHECK(vm->rotation_speed.z == -0.5f);
    CHECK_EQ_INT(vm->color, COLOR_ARGB(0xff, 0xff, 0x40, 0x40));
    M_TearDown();
}

// Reimu A

TEST(the_orbs_fan_out_every_6_frames_mirrored_on_the_right)
{
    for (int32_t side = 0; side < 2; side++) {
        M_SetUp("reimu_a_fan", M_REIMU_A);
        const float x = side == 0 ? 100.0f : M_START_X;
        M_StartBombAt(false, (VEC3) { x, M_START_Y, 0.0f });
        M_RunTo(11);
        CHECK_EQ_INT(g_Bomb->parts[0].state, 0);
        M_RunTo(12);
        CHECK_EQ_INT(g_Bomb->parts[0].state, 1);
        CHECK_EQ_INT(g_Bomb->parts[1].state, 0);
        CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_GUN);
        M_RunTo(18);
        const BOMB_PART *const orb = &g_Bomb->parts[1];
        const float sign = side == 0 ? 1.0f : -1.0f;
        const float angle = Angle_AddNormalize(
            (float)(int32_t)sign * MATH_TWO_PI / 8.0f - MATH_HALF_PI, 0.0f);
        CHECK(orb->angle == angle);
        CHECK(orb->speed == 15.0f - 0.4f);
        float vx;
        float vy;
        X87_SinCosScale(angle, orb->speed, &vx, &vy);
        CHECK(orb->velocity.x == vx && orb->velocity.y == vy);
        CHECK(orb->pos.x == x + vx && orb->pos.y == M_START_Y + vy);
        CHECK_EQ_INT(orb->vms[3].script_index, 0x488);
        M_TearDown();
    }
}

TEST(the_orbs_launch_into_12_parts_but_only_8_move)
{
    M_SetUp("reimu_a_twelve", M_REIMU_A);
    M_StartBomb(false);
    M_RunTo(77);
    CHECK_EQ_INT(g_Bomb->parts[11].state, 0);
    Sound_Reset();
    M_RunTo(78);
    const BOMB_PART *const orb = &g_Bomb->parts[11];
    CHECK_EQ_INT(orb->state, 1);
    CHECK_EQ_INT(orb->vms[0].script_index, 0x485);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_GUN);
    M_RunTo(84);
    CHECK(orb->pos.x == M_START_X && orb->pos.y == M_START_Y);
    CHECK(orb->speed == 15.0f);
    CHECK_EQ_INT(g_Bomb->parts[12].state, 0);
    M_TearDown();
}

TEST(a_flying_orb_carries_a_box_and_a_clear_circle)
{
    M_SetUp("reimu_a_box", M_REIMU_A);
    M_StartBomb(false);
    M_RunTo(12);
    const VEC3 pos = g_Bomb->parts[0].pos;
    M_Frame();
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    CHECK(box->pos.x == pos.x && box->pos.y == pos.y);
    CHECK(box->size.x == 48.0f && box->size.y == 48.0f);
    CHECK_EQ_INT(box->damage, 8);
    CHECK(M_FindCircle(pos.x, pos.y, 128.0f) != nullptr);
    M_TearDown();
}

TEST(a_bursting_orb_loses_its_400_box_to_the_flying_box)
{
    M_SetUp("reimu_a_burst", M_REIMU_A);
    M_StartBomb(false);
    M_RunTo(12);
    const BOMB_PART *const orb = &g_Bomb->parts[0];
    while (orb->speed - 0.4f >= -10.0f) {
        M_Frame();
    }
    fake_Effect.spawn_count = 0;
    fake_ScreenEffect.call_count = 0;
    Sound_Reset();
    const VEC3 pos = orb->pos;
    M_Frame();
    CHECK_EQ_INT(orb->state, 2);
    CHECK(orb->velocity.x == 0.0f && orb->velocity.y == 0.0f);
    CHECK(orb->pos.x == pos.x && orb->pos.y == pos.y);
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    CHECK(box->size.x == 48.0f);
    CHECK_EQ_INT(box->damage, 8);
    const BOMB_CLEAR_AREA *const burst = M_FindCircle(pos.x, pos.y, 64.0f);
    CHECK(burst != nullptr);
    CHECK(burst->radius_growth == 4.2666669f);
    CHECK_EQ_INT(burst->frames_left, 30);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_PARTICLE + 2);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 8);
    CHECK_EQ_INT(fake_Effect.spawns[1].type, EFFECT_SHOCKWAVE);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_SHOT_0_ALT);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 16, 8, 0));
    CHECK_EQ_INT(orb->vms[0].pending_interrupt, 0);
    CHECK(orb->vms[0].pc < 0);
    M_Frame();
    CHECK(box->size.x == 256.0f);
    CHECK_EQ_INT(box->damage, 2);
    for (int32_t i = 0; i < 28; i++) {
        M_Frame();
    }
    CHECK_EQ_INT(orb->state, 2);
    M_Frame();
    CHECK_EQ_INT(orb->state, 0);
    M_TearDown();
}

TEST(the_orbs_slow_at_the_game_speed)
{
    M_SetUp("reimu_a_speed", M_REIMU_A);
    M_StartBomb(false);
    M_RunTo(12);
    const BOMB_PART *const orb = &g_Bomb->parts[0];
    const float speed = orb->speed;
    const VEC3 pos = orb->pos;
    GameTime_SlowDown(0.5f);
    M_Frame();
    CHECK(orb->speed == speed - 0.4f * 0.5f);
    CHECK(orb->pos.x == pos.x + 0.5f * orb->velocity.x);
    M_TearDown();
}

// The damage boxes and clear areas

TEST(a_damage_box_deals_its_damage_to_an_enemy_that_it_touches)
{
    M_SetUp("damage_box", M_MARISA_B);
    M_StartBomb(true);
    M_Frame();
    const BOMB_DAMAGE_BOX box = g_Bomb->damage_boxes[0];
    CHECK(box.size.x > 0.0f);
    const VEC3 edge = { box.pos.x + box.size.x * 0.5f, box.pos.y, 0.0f };
    const VEC3 past = { edge.x + 1.0f, box.pos.y, 0.0f };
    int32_t hits;
    CHECK_EQ_INT(Bomb_DamageEnemy(edge, past, &hits), box.damage);
    CHECK_EQ_INT(hits, 1);
    CHECK_EQ_INT(
        g_Bomb->damage_boxes[0].damage_dealt, box.damage_dealt + box.damage);
    CHECK_EQ_INT(Bomb_DamageEnemy(past, past, &hits), 0);
    CHECK_EQ_INT(hits, 0);
    Bomb_ClearAreas();
    CHECK_EQ_INT(Bomb_DamageEnemy(box.pos, box.pos, &hits), 0);
    CHECK_EQ_INT(hits, 0);
    M_TearDown();
}

TEST(a_clear_circle_grows_and_is_freed_after_its_frames)
{
    M_SetUp("circle_frames", M_REIMU_A);
    Bomb_AddClearCircle(
        (VEC3) { 100.0f, 100.0f, 0.0f }, 10.0f, 2.0f, 2, ITEM_FULL_POWER);
    const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[0];
    Bomb_ClearAreas();
    CHECK(area->radius == 12.0f);
    Bomb_ClearAreas();
    CHECK(area->radius == 14.0f);
    Bomb_ClearAreas();
    CHECK(area->radius == 0.0f);
    Bomb_AddClearArea((VEC3) { 1.0f, 1.0f, 0.0f }, 4.0f, 4.0f, ITEM_POWER);
    CHECK(area->width == 4.0f && area->item == ITEM_POWER);
    Bomb_ClearAreas();
    CHECK(area->width == 0.0f);
    M_TearDown();
}

TEST(the_clear_areas_take_the_first_free_else_the_last)
{
    M_SetUp("clear_slots", M_REIMU_A);
    const VEC3 pos = { 1.0f, 1.0f, 0.0f };
    const BOMB_CLEAR_AREA *const areas = g_Bomb->clear_areas;
    Bomb_AddClearArea(pos, 4.0f, 4.0f, ITEM_POWER);
    CHECK(areas[0].width == 4.0f);
    Bomb_AddClearCircle(pos, 4.0f, 0.0f, 9, ITEM_POWER);
    CHECK(areas[1].radius == 4.0f);
    Bomb_ClearAreas();
    CHECK(areas[0].width == 0.0f && areas[1].radius == 4.0f);
    Bomb_AddClearArea(pos, 5.0f, 5.0f, ITEM_POWER);
    CHECK(areas[0].width == 5.0f);
    for (int32_t i = 2; i < BOMB_CLEAR_AREA_COUNT; i++) {
        Bomb_AddClearArea(pos, 1.0f, 1.0f, ITEM_POWER);
    }
    Bomb_AddClearArea(pos, 6.0f, 6.0f, ITEM_POWER);
    CHECK(areas[BOMB_CLEAR_AREA_COUNT - 1].width == 6.0f);
    CHECK(areas[BOMB_CLEAR_AREA_COUNT - 2].width == 1.0f);
    M_TearDown();
}

// Reimu A focused

// Mirrors the steering of a homing orb to aim.
static void M_Steer(BOMB_PART *const orb, const VEC3 aim)
{
    float x = aim.x - orb->pos.x;
    float y = aim.y - orb->pos.y;
    float len = X87_Sqrt(x * x + y * y) / (orb->homing_speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = X87_Sqrt(x * x + y * y);
    orb->homing_speed = len > 10.0f ? 10.0f : len;
    if (orb->homing_speed < 1.0f) {
        orb->homing_speed = 1.0f;
    }
    orb->velocity.x = x * orb->homing_speed / len;
    orb->velocity.y = y * orb->homing_speed / len;
    orb->pos.x += orb->velocity.x;
    orb->pos.y += orb->velocity.y;
}

TEST(a_homing_orb_launches_at_a_random_angle_into_parts_1_to_7)
{
    M_SetUp("reimu_a_focused_launch", M_REIMU_A);
    M_StartBomb(true);
    M_RunTo(79);
    for (int32_t i = 0; i < 8; i++) {
        CHECK_EQ_INT(g_Bomb->parts[i].state, 0);
    }
    RANDOM rng = *g_Random;
    M_RunTo(80);
    const float angle = RandomReference_F32(&rng) * MATH_TWO_PI - MATH_PI;
    CHECK_EQ_INT(g_Random->generated, rng.generated);
    BOMB_PART expected = { .homing_speed = 8.0f, .pos = g_Player.pos };
    X87_SinCosScale(angle, 8.0f, &expected.velocity.x, &expected.velocity.y);
    M_Steer(&expected, g_Player.pos);
    const BOMB_PART *const orb = &g_Bomb->parts[1];
    CHECK_EQ_INT(orb->state, 1);
    CHECK(orb->homing_speed == expected.homing_speed);
    CHECK(orb->velocity.x == expected.velocity.x);
    CHECK(orb->velocity.y == expected.velocity.y);
    CHECK(orb->pos.x == expected.pos.x && orb->pos.y == expected.pos.y);
    M_RunTo(176);
    CHECK_EQ_INT(g_Bomb->parts[0].state, 0);
    CHECK_EQ_INT(g_Bomb->parts[7].state, 1);
    M_TearDown();
}

TEST(a_homing_orb_relaunches_on_each_call_of_its_frame_below_full_speed)
{
    M_SetUp("reimu_a_focused_slow", M_REIMU_A);
    M_StartBomb(true);
    M_RunTo(79);
    GameTime_SlowDown(0.5f);
    const int32_t generated = g_Random->generated;
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(g_Bomb->timer.current, 80);
    const int32_t per_launch = g_Random->generated - generated;
    CHECK(per_launch > 0);
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(g_Bomb->timer.current, 81);
    CHECK_EQ_INT(g_Random->generated - generated, 2 * per_launch);
    M_TearDown();
}

TEST(a_homing_orb_bursts_after_100_damage_and_keeps_flying)
{
    M_SetUp("reimu_a_focused_burst", M_REIMU_A);
    M_StartBomb(true);
    M_RunTo(80);
    const BOMB_PART *const orb = &g_Bomb->parts[1];
    M_HitBox(1, g_Bomb->damage_boxes[1].pos, 100);
    fake_Effect.spawn_count = 0;
    M_Frame();
    CHECK_EQ_INT(orb->state, 2);
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[1];
    CHECK(box->size.x == 256.0f && box->size.y == 256.0f);
    CHECK_EQ_INT(box->damage, 400);
    const VEC3 velocity = orb->velocity;
    CHECK(velocity.x != 0.0f || velocity.y != 0.0f);
    CHECK_EQ_INT(fake_Effect.spawn_count, 2);
    bool found = false;
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[i];
        found |= area->radius == 32.0f && area->radius_growth == 6.6666665f
            && area->frames_left == 15;
    }
    CHECK(found);
    const VEC3 pos = orb->pos;
    M_Frame();
    CHECK(orb->pos.x == pos.x + velocity.x);
    CHECK(box->size.x == 0.0f);
    M_TearDown();
}

TEST(the_homing_orbs_burst_in_the_last_30_frames)
{
    M_SetUp("reimu_a_focused_last", M_REIMU_A);
    M_StartBomb(true);
    M_RunTo(269);
    CHECK_EQ_INT(g_Bomb->parts[7].state, 1);
    M_RunTo(270);
    for (int32_t i = 1; i < 8; i++) {
        CHECK_EQ_INT(g_Bomb->parts[i].state, 2);
    }
    M_TearDown();
}

// Reimu B

TEST(the_barriers_start_through_the_player)
{
    M_SetUp("reimu_b_start", M_REIMU_B);
    M_StartBombAt(false, (VEC3) { 100.0f, 300.0f, 0.0f });
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_POWER_1);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 60, 2, 6));
    const BOMB_PART *const parts = g_Bomb->parts;
    CHECK(parts[0].pos.x == 100.0f && parts[0].pos.y == 224.0f);
    CHECK(parts[0].pos.z == 0.42f);
    CHECK(parts[1].pos.x == 192.0f && parts[1].pos.y == 300.0f);
    CHECK(parts[3].pos.z == 0.405f);
    CHECK_EQ_INT(parts[3].vms[0].script_index, 0x48c);
    CHECK(g_Bomb->damage_boxes[0].size.x == 0.0f);
    M_TearDown();
}

TEST(the_barriers_move_their_boxes_on_odd_frames_only)
{
    M_SetUp("reimu_b_odd", M_REIMU_B);
    M_StartBombAt(false, (VEC3) { 100.0f, 300.0f, 0.0f });
    M_Frame();
    const BOMB_CLEAR_AREA *const areas = g_Bomb->clear_areas;
    const BOMB_DAMAGE_BOX *const boxes = g_Bomb->damage_boxes;
    CHECK(areas[0].x == 100.0f + M_OFFSET_X);
    CHECK(areas[0].y == 224.0f + M_OFFSET_Y);
    CHECK(areas[0].width == 62.0f && areas[0].height == 448.0f);
    CHECK(areas[1].x == 192.0f + M_OFFSET_X);
    CHECK(areas[1].width == 384.0f && areas[1].height == 62.0f);
    CHECK(boxes[0].pos.x == 100.0f + M_OFFSET_X);
    CHECK(boxes[0].size.x == 62.0f && boxes[0].size.y == 448.0f);
    CHECK_EQ_INT(boxes[0].damage, 16);
    M_Frame();
    CHECK(boxes[0].size.x == 0.0f);
    CHECK(areas[0].x == 100.0f && areas[0].y == 300.0f);
    CHECK(areas[3].width == 384.0f);
    M_TearDown();
}

TEST(the_barriers_and_boundary_shake_again_at_frame_60)
{
    for (int32_t focused = 0; focused < 2; focused++) {
        M_SetUp("reimu_b_shake", M_REIMU_B);
        M_StartBomb(focused != 0);
        M_RunTo(59);
        CHECK_EQ_INT(fake_ScreenEffect.call_count, 1);
        M_RunTo(60);
        CHECK_EQ_INT(fake_ScreenEffect.call_count, 2);
        CHECK(M_SameShake(&fake_ScreenEffect.calls[1], 80, 20, 0));
        M_TearDown();
    }
}

TEST(the_boundary_hits_on_every_frame_around_the_start)
{
    M_SetUp("reimu_b_focused", M_REIMU_B);
    M_StartBombAt(true, (VEC3) { 100.0f, 300.0f, 0.0f });
    const BOMB_CLEAR_AREA *const circle = M_FindCircle(100.0f, 300.0f, 192.0f);
    CHECK(circle != nullptr);
    CHECK(circle->radius_growth == 0.384f);
    CHECK_EQ_INT(circle->frames_left, 210);
    CHECK_EQ_INT(g_Bomb->parts[0].vms[2].script_index, 0x48f);
    g_Player.pos.x = 50.0f;
    for (int32_t i = 0; i < 2; i++) {
        M_Frame();
        const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
        CHECK(box->pos.x == 100.0f + M_OFFSET_X);
        CHECK(box->pos.y == 300.0f + M_OFFSET_Y);
        CHECK(box->size.x == 256.0f && box->size.y == 256.0f);
        CHECK_EQ_INT(box->damage, 18);
    }
    M_TearDown();
}

// Marisa A

TEST(the_stars_go_out_in_eight_directions)
{
    M_SetUp("marisa_a_start", M_MARISA_A);
    M_StartBomb(false);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_POWER_1);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 120, 4, 1));
    for (int32_t i = 0; i < 8; i++) {
        const BOMB_PART *const star = &g_Bomb->parts[i];
        float vx;
        float vy;
        X87_SinCosScale((float)i * MATH_TWO_PI / 8.0f, 2.0f, &vx, &vy);
        CHECK(star->velocity.x == vx && star->velocity.y == vy);
        CHECK(star->pos.x == M_START_X && star->pos.y == M_START_Y);
        CHECK_EQ_INT(star->vms[0].script_index, 0x405 + i % 3);
    }
    M_TearDown();
}

TEST(the_stars_set_their_boxes_two_frames_in_three)
{
    M_SetUp("marisa_a_boxes", M_MARISA_A);
    M_StartBomb(false);
    GameTime_SlowDown(0.5f);
    M_Frame();
    const BOMB_PART *const star = &g_Bomb->parts[2];
    CHECK(star->pos.x == M_START_X + star->velocity.x * 0.5f);
    CHECK(star->pos.y == M_START_Y + star->velocity.y * 0.5f);
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[2];
    CHECK(box->pos.x == star->pos.x && box->pos.y == star->pos.y);
    CHECK(box->size.x == 128.0f && box->size.y == 128.0f);
    CHECK_EQ_INT(box->damage, 8);
    CHECK(M_FindCircle(star->pos.x, star->pos.y, 96.0f) != nullptr);
    M_Frame();
    CHECK(box->size.x == 0.0f);
    GameTime_Resume();
    M_Frame();
    CHECK_EQ_INT(g_Bomb->timer.current, 3);
    CHECK(box->size.x == 128.0f);
    M_Frame();
    CHECK(box->size.x == 0.0f);
    CHECK_EQ_INT(M_CountAreas(), 0);
    M_TearDown();
}

// Marisa A focused

static float M_MilkyWayAngle(RANDOM *const rng)
{
    return RandomReference_F32(rng) * 0.3926991f - 0.19634955f - MATH_HALF_PI;
}

TEST(a_milky_way_star_draws_its_velocity_then_its_acceleration)
{
    M_SetUp("marisa_a_focused_rng", M_MARISA_A);
    RANDOM rng = *g_Random;
    Bomb_Start(true, g_Player.pos, g_Player.homing_target);
    const float angle = M_MilkyWayAngle(&rng);
    const float turn = M_MilkyWayAngle(&rng);
    CHECK_EQ_INT(g_Random->generated, rng.generated);
    VEC3 velocity = {};
    VEC3 acceleration = {};
    X87_SinCosScale(angle, -5.0f, &velocity.x, &velocity.y);
    X87_SinCosScale(turn, 0.24f, &acceleration.x, &acceleration.y);
    const BOMB_PART *const star = &g_Bomb->parts[0];
    CHECK_EQ_INT(star->state, 1);
    CHECK(star->acceleration.x == acceleration.x);
    CHECK(star->acceleration.y == acceleration.y);
    CHECK(star->pos.x == M_START_X + velocity.x);
    CHECK(star->velocity.x == velocity.x + acceleration.x);
    CHECK(star->velocity.y == velocity.y + acceleration.y);
    CHECK(star->trail[0].x == M_START_X && star->trail[7].y == M_START_Y);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_SHOT_0);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 120, 4, 1));
    M_TearDown();
}

TEST(the_milky_way_launches_a_star_every_6_frames_up_to_24)
{
    M_SetUp("marisa_a_focused_launch", M_MARISA_A);
    M_StartBomb(true);
    M_RunTo(5);
    CHECK_EQ_INT(g_Bomb->parts[1].state, 0);
    M_RunTo(6);
    CHECK_EQ_INT(g_Bomb->parts[1].state, 1);
    CHECK_EQ_INT(g_Bomb->parts[1].vms[0].script_index, 0x406);
    M_RunTo(138);
    CHECK_EQ_INT(g_Bomb->parts[23].state, 1);
    const int32_t generated = g_Random->generated;
    M_RunTo(144);
    CHECK_EQ_INT(g_Random->generated, generated);
    CHECK_EQ_INT(g_Bomb->parts[24].state, 0);
    M_TearDown();
}

TEST(a_milky_way_star_stops_hitting_after_80_damage_and_frees_off_the_top)
{
    M_SetUp("marisa_a_focused_box", M_MARISA_A);
    M_StartBomb(true);
    const BOMB_PART *const star = &g_Bomb->parts[0];
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    M_Frame();
    CHECK(box->size.x == 128.0f);
    CHECK_EQ_INT(box->damage, 12);
    CHECK(box->pos.x == star->pos.x && box->pos.y == star->pos.y);
    M_HitBox(0, box->pos, 80);
    M_Frame();
    CHECK(box->size.x == 0.0f);
    CHECK(M_FindCircle(star->pos.x, star->pos.y, 96.0f) != nullptr);
    while (star->state != 0 && g_Bomb->running) {
        CHECK(star->pos.y >= -256.0f);
        M_Frame();
    }
    CHECK_EQ_INT(star->state, 0);
    CHECK(star->pos.y < -256.0f);
    CHECK(M_FindCircle(star->pos.x, star->pos.y, 96.0f) != nullptr);
    M_TearDown();
}

// Marisa B

TEST(the_lasers_turn_away_from_the_start_side_faster_over_time)
{
    for (int32_t side = 0; side < 2; side++) {
        M_SetUp("marisa_b_turn", M_MARISA_B);
        const float x = side == 0 ? 100.0f : M_START_X;
        M_StartBombAt(false, (VEC3) { x, M_START_Y, 0.0f });
        CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_SPARK);
        const BOMB_PART *const laser = &g_Bomb->parts[1];
        float angle = MATH_TWO_PI / 3.0f - MATH_HALF_PI;
        CHECK(laser->laser_angle == angle);
        CHECK_EQ_INT(laser->vms[0].script_index, 0x40d);
        const float pi = side == 0 ? MATH_PI : -MATH_PI;
        for (int32_t frame = 1; frame < 3; frame++) {
            M_Frame();
            angle =
                Angle_AddNormalize(angle, (float)frame * pi / 30.0f / 300.0f);
            CHECK(laser->laser_angle == angle);
        }
        M_TearDown();
    }
}

TEST(each_laser_carries_six_boxes_along_its_sprite)
{
    M_SetUp("marisa_b_boxes", M_MARISA_B);
    M_StartBomb(false);
    M_Frame();
    for (int32_t i = 0; i < 3; i++) {
        const BOMB_PART *const laser = &g_Bomb->parts[i];
        const float angle = laser->laser_angle;
        const float c = X87_Cos(angle);
        const float s = X87_Sin(angle);
        CHECK(
            laser->vms[0].pos.x == M_START_X + c * M_SPRITE_SIZE * 1.0f / 2.0f);
        CHECK(
            laser->vms[0].pos.y == M_START_Y + s * M_SPRITE_SIZE * 1.0f / 2.0f);
        float len = 32.0f;
        for (int32_t k = 0; k < 6; k++) {
            const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[i * 6 + k];
            CHECK(box->pos.x == M_START_X + c * len);
            CHECK(box->pos.y == M_START_Y + s * len);
            CHECK(box->size.x == 128.0f && box->size.y == 128.0f);
            CHECK_EQ_INT(box->damage, 10);
            CHECK(M_FindCircle(box->pos.x, box->pos.y, 64.0f) != nullptr);
            len += M_SPRITE_SIZE * 1.0f / 5.0f;
        }
    }
    CHECK(g_Bomb->damage_boxes[18].size.x == 0.0f);
    M_TearDown();
}

TEST(the_lasers_shake_the_screen_at_frames_20_and_80)
{
    M_SetUp("marisa_b_shake", M_MARISA_B);
    M_StartBomb(false);
    M_RunTo(19);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 0);
    M_RunTo(20);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 60, 1, 7));
    M_RunTo(80);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 2);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[1], 100, 24, 0));
    M_TearDown();
}

// Marisa B focused

TEST(the_spark_sets_its_box_three_frames_in_four)
{
    M_SetUp("marisa_b_focused_boxes", M_MARISA_B);
    M_StartBomb(true);
    CHECK_EQ_INT(g_Bomb->parts[0].vms[3].script_index, 0x40b);
    M_Frame();
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    CHECK(box->pos.x == 192.0f && box->pos.y == M_START_Y / 2.0f);
    CHECK(box->size.x == 384.0f && box->size.y == M_START_Y);
    CHECK_EQ_INT(box->damage, 23);
    const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[0];
    CHECK(area->x == 192.0f && area->y == M_START_Y / 2.0f);
    CHECK(area->width == 384.0f && area->height == M_START_Y);
    M_RunTo(3);
    CHECK(box->size.x == 384.0f);
    M_RunTo(4);
    CHECK(box->size.x == 0.0f);
    M_TearDown();
}

TEST(the_spark_shakes_the_screen_at_frames_60_and_120)
{
    M_SetUp("marisa_b_focused_shake", M_MARISA_B);
    M_StartBomb(true);
    M_RunTo(59);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 0);
    M_RunTo(60);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 60, 1, 7));
    M_RunTo(120);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 2);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[1], 200, 24, 0));
    M_TearDown();
}

// Sakuya A

typedef struct {
    float angle;
    float speed;
    float speed_step;
    float turn;
} M_KNIFE;

static M_KNIFE M_DrawKnife(RANDOM *const rng)
{
    M_KNIFE knife;
    knife.angle = RandomReference_F32(rng) * MATH_TWO_PI - MATH_PI;
    knife.speed = RandomReference_F32(rng) * 6.0f + 5.5f;
    knife.speed_step = RandomReference_F32(rng) * 0.1f + 0.1f;
    knife.turn = RandomReference_F32(rng) * 0.06283186f - 0.031415927f;
    return knife;
}

TEST(the_knives_start_with_the_knife_effect)
{
    M_SetUp("sakuya_a_start", M_SAKUYA_A);
    M_StartBomb(false);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_KNIFE_BOMB);
    CHECK(
        fake_Effect.spawns[0].pos.x == M_START_X
        && fake_Effect.spawns[0].pos.y == M_START_Y);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 1);
    CHECK_EQ_INT(fake_Effect.spawns[0].color, COLOR_WHITE);
    CHECK(g_Bomb->parts[0].effect == &fake_Effect.effects[0]);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_POWER_0);
    M_TearDown();
}

TEST(the_knives_fly_five_at_a_time_from_frame_60_to_120)
{
    M_SetUp("sakuya_a_throw", M_SAKUYA_A);
    M_StartBomb(false);
    g_Player.pos.x = 100.0f;
    M_RunTo(59);
    CHECK_EQ_INT(g_Bomb->parts[0].state, 0);
    RANDOM rng = *g_Random;
    M_RunTo(60);
    M_KNIFE expected[5];
    for (int32_t i = 0; i < 5; i++) {
        expected[i] = M_DrawKnife(&rng);
        CHECK_EQ_INT(g_Bomb->parts[i].state, 1);
        CHECK_EQ_INT(g_Bomb->parts[i].vms[0].script_index, 0x405 + i % 2);
    }
    CHECK_EQ_INT(g_Random->generated, rng.generated);
    CHECK_EQ_INT(g_Bomb->parts[5].state, 0);
    const BOMB_PART *const knife = &g_Bomb->parts[0];
    VEC3 velocity = {};
    X87_SinCosScale(expected[0].angle, 24.0f, &velocity.x, &velocity.y);
    CHECK(knife->angle == expected[0].angle);
    CHECK(knife->speed == expected[0].speed);
    CHECK(knife->speed_step == expected[0].speed_step);
    CHECK(knife->acceleration.x == expected[0].turn);
    CHECK(knife->pos.x == M_START_X + velocity.x);
    CHECK(knife->pos.y == M_START_Y + velocity.y);
    const VEC3 pos = knife->pos;
    M_Frame();
    CHECK_EQ_INT(g_Bomb->parts[9].state, 1);
    CHECK_EQ_INT(g_Bomb->parts[10].state, 0);
    const float angle = Angle_AddNormalize(expected[0].angle, expected[0].turn);
    const float speed = expected[0].speed + expected[0].speed_step;
    X87_SinCosScale(angle, speed, &velocity.x, &velocity.y);
    CHECK(knife->angle == angle && knife->speed == speed);
    CHECK(knife->velocity.x == velocity.x && knife->velocity.y == velocity.y);
    CHECK(knife->pos.x == pos.x + velocity.x);
    CHECK(knife->pos.y == pos.y + velocity.y);
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    CHECK(box->pos.x == knife->pos.x && box->pos.y == knife->pos.y);
    CHECK(box->size.x == 24.0f && box->size.y == 24.0f);
    CHECK_EQ_INT(box->damage, 10);
    CHECK(M_FindCircle(knife->pos.x, knife->pos.y, 32.0f) != nullptr);
    M_RunTo(120);
    const int32_t generated = g_Random->generated;
    M_Frame();
    CHECK_EQ_INT(g_Random->generated, generated);
    M_TearDown();
}

TEST(the_knives_throw_turn_and_speed_up_on_each_call_below_full_speed)
{
    M_SetUp("sakuya_a_slow", M_SAKUYA_A);
    M_StartBomb(false);
    M_RunTo(59);
    GameTime_SlowDown(0.5f);
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(g_Bomb->timer.current, 60);
    const BOMB_PART *const knife = &g_Bomb->parts[0];
    const float angle = knife->angle;
    const float speed = knife->speed;
    const VEC3 pos = knife->pos;
    CHECK_EQ_INT(g_Bomb->parts[5].state, 0);
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(g_Bomb->timer.current, 61);
    CHECK_EQ_INT(g_Bomb->parts[9].state, 1);
    CHECK(knife->angle == Angle_AddNormalize(angle, knife->acceleration.x));
    CHECK(knife->speed == speed + knife->speed_step);
    CHECK(knife->pos.x == pos.x + knife->velocity.x * 0.5f);
    M_TearDown();
}

TEST(a_knife_stops_hitting_after_30_damage_and_frees_off_the_play_area)
{
    M_SetUp("sakuya_a_hit", M_SAKUYA_A);
    M_StartBomb(false);
    M_RunTo(61);
    const BOMB_PART *const knife = &g_Bomb->parts[0];
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    M_HitBox(0, box->pos, 30);
    const VEC3 pos = knife->pos;
    const float speed = knife->speed;
    M_Frame();
    CHECK_EQ_INT(knife->vms[0].script_index, 0x460);
    CHECK_EQ_INT(box->damage_dealt, 999);
    CHECK(box->size.x == 0.0f);
    CHECK(knife->pos.x == pos.x && knife->pos.y == pos.y);
    CHECK(knife->speed == speed + knife->speed_step);
    CHECK_EQ_INT(knife->state, 1);
    // A knife that was not hit flies on until it leaves the play area.
    int32_t i = 1;
    while (g_Bomb->damage_boxes[i].damage_dealt != 0) {
        i++;
    }
    const BOMB_PART *const free_knife = &g_Bomb->parts[i];
    const int32_t script = free_knife->vms[0].script_index;
    while (free_knife->state != 0 && g_Bomb->running) {
        CHECK(Playfield_IsInArea(
            free_knife->pos.x, free_knife->pos.y, 64.0f, 64.0f));
        M_Frame();
    }
    CHECK_EQ_INT(free_knife->state, 0);
    CHECK(!Playfield_IsInArea(
        free_knife->pos.x, free_knife->pos.y, 64.0f, 64.0f));
    CHECK_EQ_INT(free_knife->vms[0].script_index, script);
    M_TearDown();
}

// Sakuya A focused

TEST(the_doll_throws_two_knives_every_2_frames_from_frame_20)
{
    M_SetUp("sakuya_a_focused_throw", M_SAKUYA_A);
    M_StartBomb(true);
    M_RunTo(19);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 0);
    RANDOM rng = *g_Random;
    M_RunTo(20);
    for (int32_t k = 0; k < 2; k++) {
        const int32_t i = k * 48;
        const BOMB_PART *const knife = &g_Bomb->parts[i];
        const float speed = RandomReference_F32(&rng) * 1.0f + 0.5f;
        const float step = RandomReference_F32(&rng) * 0.1f + 0.03f;
        CHECK_EQ_INT(RandomReference_U16InRange(&rng, 1), 0);
        const float angle = (float)i * MATH_TWO_PI / 96.0f - MATH_PI;
        CHECK_EQ_INT(knife->state, 1);
        CHECK_EQ_INT(knife->vms[0].script_index, 0x407);
        CHECK(knife->angle == angle);
        CHECK(knife->speed == speed + step);
        CHECK(knife->acceleration.x == -0.15707964f);
        CHECK_EQ_INT(knife->timer.current, 1);
        VEC3 out = {};
        VEC3 velocity = {};
        X87_SinCosScale(angle, 24.0f, &out.x, &out.y);
        X87_SinCosScale(angle, speed + step, &velocity.x, &velocity.y);
        CHECK(knife->pos.x == M_START_X + out.x + velocity.x);
        CHECK(knife->pos.y == M_START_Y + out.y + velocity.y);
        const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[i];
        CHECK(box->pos.x == knife->pos.x && box->size.x == 24.0f);
        CHECK_EQ_INT(box->damage, 22);
    }
    CHECK_EQ_INT(g_Random->generated, rng.generated);
    CHECK_EQ_INT(g_Bomb->parts[1].state, 0);
    M_RunTo(22);
    CHECK_EQ_INT(g_Bomb->parts[1].vms[0].script_index, 0x408);
    CHECK_EQ_INT(g_Bomb->parts[49].state, 1);
    M_RunTo(114);
    CHECK_EQ_INT(g_Bomb->parts[47].state, 1);
    CHECK_EQ_INT(g_Bomb->parts[95].state, 1);
    M_TearDown();
}

TEST(the_doll_restarts_its_sound_and_shake_on_each_call)
{
    M_SetUp("sakuya_a_focused_shake", M_SAKUYA_A);
    M_StartBomb(true);
    M_RunTo(19);
    GameTime_SlowDown(0.5f);
    Sound_Reset();
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 1);
    CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 120, 4, 1));
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_POWER_1);
    Sound_Reset();
    const int32_t generated = g_Random->generated;
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(g_Bomb->timer.current, 21);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_POWER_1);
    CHECK_EQ_INT(g_Random->generated, generated);
    GameTime_Resume();
    M_RunTo(115);
    const int32_t shakes = fake_ScreenEffect.call_count;
    M_Frame();
    CHECK_EQ_INT(fake_ScreenEffect.call_count, shakes);
    M_TearDown();
}

TEST(the_knife_effect_follows_the_player_to_frame_60)
{
    M_SetUp("sakuya_a_focused_effect", M_SAKUYA_A);
    M_StartBomb(true);
    M_RunTo(59);
    g_Player.pos.x = 100.0f;
    M_Frame();
    CHECK(fake_Effect.effects[0].pos.x == 100.0f);
    g_Player.pos.x = 120.0f;
    M_Frame();
    CHECK(fake_Effect.effects[0].pos.x == 100.0f);
    M_TearDown();
}

TEST(a_doll_knife_spins_in_place_then_flies_at_the_target)
{
    M_SetUp("sakuya_a_focused_spin", M_SAKUYA_A);
    M_StartBomb(true);
    M_RunTo(48);
    const BOMB_PART *const knife = &g_Bomb->parts[0];
    CHECK_EQ_INT(knife->timer.current, 29);
    M_Frame();
    const VEC3 pos = knife->pos;
    float angle = knife->angle;
    for (int32_t i = 0; i < 40; i++) {
        M_Frame();
        angle = Angle_AddNormalize(angle, -0.15707964f);
        CHECK(knife->angle == angle);
        CHECK(knife->velocity.x == 0.0f && knife->velocity.y == 0.0f);
        CHECK(knife->pos.x == pos.x && knife->pos.y == pos.y);
    }
    CHECK_EQ_INT(knife->timer.current, 70);
    const VEC3 target = { 300.0f, 50.0f, 0.0f };
    g_Player.homing_target = target;
    M_Frame();
    angle =
        Angle_AddNormalize(X87_Atan2(target.y - pos.y, target.x - pos.x), 0.0f);
    CHECK(knife->angle == angle);
    CHECK(knife->speed == 14.0f + knife->speed_step);
    float vx;
    float vy;
    X87_SinCosScale(angle, knife->speed, &vx, &vy);
    CHECK(knife->pos.x == pos.x + vx && knife->pos.y == pos.y + vy);
    M_TearDown();
}

TEST(a_doll_knife_bursts_on_its_first_hit)
{
    M_SetUp("sakuya_a_focused_hit", M_SAKUYA_A);
    M_StartBomb(true);
    M_RunTo(20);
    const BOMB_PART *const knife = &g_Bomb->parts[0];
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    // Hits the bottom edge of the box of knife 0, past that of knife 1.
    const VEC3 edge = { box->pos.x, box->pos.y + 11.5f, 0.0f };
    M_HitBox(0, edge, 1);
    CHECK_EQ_INT(g_Bomb->damage_boxes[1].damage_dealt, 0);
    fake_Effect.spawn_count = 0;
    const VEC3 pos = knife->pos;
    M_Frame();
    CHECK_EQ_INT(knife->vms[0].script_index, 0x460);
    CHECK_EQ_INT(box->damage_dealt, 999);
    CHECK(box->size.x == 0.0f);
    CHECK(knife->pos.x == pos.x && knife->pos.y == pos.y);
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_EXPLOSION);
    CHECK(
        fake_Effect.spawns[0].pos.x == pos.x
        && fake_Effect.spawns[0].pos.y == pos.y);
    CHECK_EQ_INT(
        fake_Effect.spawns[0].color, COLOR_ARGB(0xff, 0xff, 0x80, 0xff));
    M_Frame();
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    M_TearDown();
}

// Sakuya B

TEST(the_square_stops_the_bullets_at_frames_0_60_and_120)
{
    M_SetUp("sakuya_b_stop", M_SAKUYA_B);
    M_StartBomb(false);
    CHECK_EQ_INT(fake_Bullet.stop_count, 1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_SPARK);
    M_RunTo(59);
    CHECK_EQ_INT(fake_Bullet.stop_count, 1);
    M_RunTo(60);
    CHECK_EQ_INT(fake_Bullet.stop_count, 2);
    M_RunTo(119);
    CHECK_EQ_INT(fake_Bullet.stop_count, 2);
    M_RunTo(120);
    CHECK_EQ_INT(fake_Bullet.stop_count, 3);
    CHECK(g_Player.state.bomb_started);
    M_TearDown();
}

TEST(the_square_puts_four_sprites_in_the_corners_at_frame_30)
{
    M_SetUp("sakuya_b_corners", M_SAKUYA_B);
    M_StartBomb(false);
    M_RunTo(29);
    CHECK_EQ_INT(g_Bomb->parts[0].state, 0);
    M_RunTo(30);
    static const VEC2 corners[] = {
        { 64.0f, 96.0f },
        { 320.0f, 96.0f },
        { 64.0f, 352.0f },
        { 320.0f, 352.0f },
    };
    for (int32_t i = 0; i < 4; i++) {
        const BOMB_PART *const part = &g_Bomb->parts[i];
        CHECK_EQ_INT(part->state, 1);
        CHECK_EQ_INT(part->vms[0].script_index, 0x409 + i);
        CHECK(part->vms[0].pos.x == corners[i].x);
        CHECK(part->vms[0].pos.y == corners[i].y);
        CHECK(part->vms[0].pos.z == 0.49f);
    }
    M_TearDown();
}

TEST(the_square_hits_the_play_area_on_multiples_of_4_from_frame_30)
{
    M_SetUp("sakuya_b_box", M_SAKUYA_B);
    M_StartBomb(false);
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    M_RunTo(28);
    CHECK(box->size.x == 0.0f);
    M_RunTo(31);
    CHECK(box->size.x == 0.0f);
    M_RunTo(32);
    CHECK(box->pos.x == 192.0f && box->pos.y == 224.0f);
    CHECK(box->size.x == 352.0f && box->size.y == 416.0f);
    CHECK_EQ_INT(box->damage, 3);
    M_RunTo(33);
    CHECK(box->size.x == 0.0f);
    M_TearDown();
}

TEST(the_squares_shake_the_screen_at_frames_40_and_100)
{
    for (int32_t focused = 0; focused < 2; focused++) {
        M_SetUp("sakuya_b_shake", M_SAKUYA_B);
        M_StartBomb(focused != 0);
        M_RunTo(39);
        CHECK_EQ_INT(fake_ScreenEffect.call_count, 0);
        M_RunTo(40);
        CHECK(M_SameShake(&fake_ScreenEffect.calls[0], 60, 1, 7));
        M_RunTo(100);
        CHECK_EQ_INT(fake_ScreenEffect.call_count, 2);
        CHECK(M_SameShake(&fake_ScreenEffect.calls[1], 70, 24, 0));
        M_TearDown();
    }
}

TEST(the_square_clears_a_circle_of_800_as_it_ends)
{
    for (int32_t focused = 0; focused < 2; focused++) {
        M_SetUp("sakuya_b_end", M_SAKUYA_B);
        M_StartBomb(focused != 0);
        M_RunTo(g_Bomb->duration - 1);
        g_Player.pos.x = 100.0f;
        M_Frame();
        CHECK(!g_Bomb->running);
        const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[0];
        CHECK(area->radius == 800.0f);
        if (focused == 0) {
            CHECK(area->x == 100.0f && area->y == M_START_Y);
            CHECK(area->width == 0.0f);
        } else {
            CHECK(area->x == 192.0f && area->y == 224.0f);
            CHECK(area->width == 448.0f && area->height == 512.0f);
        }
        M_TearDown();
    }
}

// Sakuya B focused

TEST(the_private_square_stops_the_bullets_at_frames_40_and_100)
{
    M_SetUp("sakuya_b_focused_stop", M_SAKUYA_B);
    M_StartBomb(true);
    CHECK_EQ_INT(fake_Bullet.stop_count, 0);
    CHECK(!g_Player.state.bomb_started);
    M_RunTo(39);
    CHECK_EQ_INT(fake_Bullet.stop_count, 0);
    M_RunTo(40);
    CHECK_EQ_INT(fake_Bullet.stop_count, 1);
    M_RunTo(100);
    CHECK_EQ_INT(fake_Bullet.stop_count, 2);
    M_TearDown();
}

TEST(the_private_square_hits_around_its_first_sprite_on_each_call)
{
    M_SetUp("sakuya_b_focused_box", M_SAKUYA_B);
    M_StartBomb(true);
    const BOMB_PART *const part = &g_Bomb->parts[0];
    CHECK_EQ_INT(part->vms[0].script_index, 0x40d);
    CHECK_EQ_INT(g_Bomb->parts[1].vms[0].script_index, 0x40e);
    const BOMB_DAMAGE_BOX *const box = &g_Bomb->damage_boxes[0];
    CHECK(box->pos.x == M_START_X && box->pos.y == M_START_Y);
    CHECK(box->size.x == 160.0f && box->size.y == 160.0f);
    CHECK_EQ_INT(box->damage, 1);
    CHECK(M_FindCircle(M_START_X, M_START_Y, 96.0f) != nullptr);
    const int32_t areas = M_CountAreas();
    GameTime_SlowDown(0.5f);
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    Bomb_Update(g_Player.pos, g_Player.homing_target);
    CHECK_EQ_INT(M_CountAreas(), areas + 2);
    M_TearDown();
}

TEST(the_private_square_pulls_its_sprites_back_to_the_player)
{
    M_SetUp("sakuya_b_focused_pull", M_SAKUYA_B);
    M_StartBomb(true);
    const BOMB_PART *const part = &g_Bomb->parts[1];
    CHECK(part->pos.x == M_START_X && part->pos.y == M_START_Y);
    CHECK(part->acceleration.y == 0.0f);
    CHECK(part->trail[31].x == M_START_X);
    g_Player.pos.x = 100.0f;
    g_Player.pos.y = 200.0f;
    M_Frame();
    const BOMB_PART before = *part;
    CHECK(before.velocity.x != 0.0f && before.velocity.y != 0.0f);
    GameTime_SlowDown(0.5f);
    M_Frame();
    const VEC3 acceleration = Vec3_Scale(
        Vec3_Scale(Vec3_Sub(g_Player.pos, before.pos), 1.0f / 1700.0f), 0.5f);
    CHECK(part->acceleration.x == acceleration.x);
    CHECK(part->acceleration.y == acceleration.y);
    const VEC3 velocity =
        Vec3_Add(before.velocity, Vec3_Scale(acceleration, 0.5f));
    CHECK(part->velocity.x == velocity.x && part->velocity.y == velocity.y);
    CHECK(part->trail[0].x == before.pos.x && part->trail[0].y == before.pos.y);
    CHECK(part->trail[1].x == before.trail[0].x);
    CHECK(part->pos.x == before.pos.x + velocity.x * 0.5f);
    CHECK(part->pos.y == before.pos.y + velocity.y * 0.5f);
    M_TearDown();
}

// Drawing

// Draws the bomb on the screen as a tick of its own.
static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    Bomb_Draw(&draw, g_Player.pos);
    Gfx_EndTick();
}

TEST(the_draw_tints_the_stage_over_the_first_and_last_60_frames)
{
    static const struct {
        int32_t frame;
        uint32_t tint;
    } cases[] = {
        { 1, COLOR_ARGB(0x80, 0x7f, 0x7f, 0x7f) },
        { 30, COLOR_ARGB(0x80, 0x58, 0x58, 0x58) },
        { 59, COLOR_ARGB(0x80, 0x32, 0x32, 0x32) },
        { 60, COLOR_ARGB(0x80, 0x30, 0x30, 0x30) },
        { 99, COLOR_ARGB(0x80, 0x30, 0x30, 0x30) },
        { 100, COLOR_ARGB(0x80, 0x30, 0x30, 0x30) },
        { 159, COLOR_ARGB(0x80, 0x7f, 0x7f, 0x7f) },
        { 160, COLOR_ARGB(0x80, 0x80, 0x80, 0x80) },
    };
    M_SetUp("draw_tint", M_SAKUYA_A);
    M_StartBomb(false);
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        M_RunTo(cases[i].frame - 1);
        CHECK_EQ_INT(g_Bomb->timer.current, cases[i].frame);
        fake_Stage.state.tint.keep = false;
        M_Draw();
        CHECK_EQ_INT(fake_Stage.tint, cases[i].tint);
        CHECK(g_Stage->tint.keep);
    }
    M_TearDown();
}

typedef struct {
    uint8_t shot;
    bool focused;
    int32_t frame;
    int32_t quads;
} M_DRAW_CASE;

TEST(each_bomb_draws_its_sprites_without_the_rng)
{
    // Reimu A has 4 orbs out at frame 30, Reimu A focused 1 at 80; Marisa
    // A focused 2 stars at 6; Sakuya A 5 knives at 60, focused 2 at 20.
    static const M_DRAW_CASE cases[] = {
        { M_REIMU_A, false, 30, 16 }, { M_REIMU_A, true, 80, 4 },
        { M_REIMU_B, false, 1, 4 },   { M_REIMU_B, true, 1, 3 },
        { M_MARISA_A, false, 1, 24 }, { M_MARISA_A, true, 6, 6 },
        { M_MARISA_B, false, 1, 3 },  { M_MARISA_B, true, 1, 4 },
        { M_SAKUYA_A, false, 60, 5 }, { M_SAKUYA_A, true, 20, 2 },
        { M_SAKUYA_B, false, 30, 4 }, { M_SAKUYA_B, true, 1, 18 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        M_SetUp("draw_each", cases[i].shot);
        M_StartBomb(cases[i].focused);
        M_RunTo(cases[i].frame);
        const RANDOM rng = *g_Random;
        M_Draw();
        CHECK_EQ_INT(GfxRecorder_QuadCount(), cases[i].quads);
        CHECK_EQ_INT(g_Random->generated, rng.generated);
        M_TearDown();
    }
}

TEST(the_orbs_draw_at_their_offsets_in_the_play_area)
{
    for (int32_t focused = 0; focused < 2; focused++) {
        M_SetUp("draw_orbs", M_REIMU_A);
        M_StartBomb(focused != 0);
        M_RunTo(focused != 0 ? 80 : 12);
        const BOMB_PART *const orb = &g_Bomb->parts[focused != 0 ? 1 : 0];
        M_Draw();
        for (int32_t k = 0; k < 4; k++) {
            const ANM_VM *const vm = &orb->vms[k];
            CHECK(vm->pos.x == 32.0f + (orb->pos.x + vm->pos_offset.x));
            CHECK(vm->pos.y == 16.0f + (orb->pos.y + vm->pos_offset.y));
            CHECK(vm->pos.z == 0.0f);
        }
        M_TearDown();
    }
}

TEST(the_barriers_and_boundary_draw_at_their_offsets)
{
    M_SetUp("draw_barriers", M_REIMU_B);
    M_StartBombAt(false, (VEC3) { 100.0f, 300.0f, 0.0f });
    M_Draw();
    const ANM_VM *vm = &g_Bomb->parts[1].vms[0];
    CHECK(vm->pos.x == 32.0f + 192.0f + M_OFFSET_X);
    CHECK(vm->pos.y == 16.0f + 300.0f + M_OFFSET_Y);
    CHECK(vm->pos.z == 0.0f);
    M_TearDown();
    M_SetUp("draw_boundary", M_REIMU_B);
    M_StartBombAt(true, (VEC3) { 100.0f, 300.0f, 0.0f });
    g_Player.pos.x = 50.0f;
    M_Draw();
    vm = &g_Bomb->parts[0].vms[2];
    CHECK(vm->pos.x == 32.0f + 100.0f + M_OFFSET_X);
    CHECK(vm->pos.y == 16.0f + 300.0f + M_OFFSET_Y);
    M_TearDown();
}

TEST(a_star_draws_three_times_the_third_moved_twice)
{
    M_SetUp("draw_stars", M_MARISA_A);
    M_StartBomb(false);
    const BOMB_PART *const star = &g_Bomb->parts[1];
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 24);
    VEC3 pos = { 32.0f + star->pos.x, 16.0f + star->pos.y, 0.0f };
    pos = Vec3_Sub(pos, Vec3_Scale(star->velocity, 6.0f));
    pos.x += -32.0f;
    pos.y += -32.0f;
    pos = Vec3_Sub(pos, Vec3_Scale(star->velocity, 2.0f));
    pos.x += 64.0f;
    pos.y += 64.0f;
    pos = Vec3_Sub(pos, Vec3_Scale(star->velocity, 2.0f));
    pos.x += -32.0f;
    pos.y += -32.0f;
    const ANM_VM *const vm = &star->vms[0];
    CHECK(vm->pos.x == pos.x && vm->pos.y == pos.y && vm->pos.z == 0.0f);
    CHECK(vm->scale_x == 1.0f && vm->scale_y == 1.0f);
    CHECK(GfxRecorder_QuadId(3) != GfxRecorder_QuadId(4));
    CHECK(GfxRecorder_QuadId(4) != GfxRecorder_QuadId(5));
    M_TearDown();
}

TEST(a_milky_way_star_draws_with_two_trail_positions)
{
    M_SetUp("draw_milky_way", M_MARISA_A);
    M_StartBomb(true);
    M_RunTo(8);
    const BOMB_PART *const star = &g_Bomb->parts[0];
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    const ANM_VM *const vm = &star->vms[0];
    CHECK(vm->pos.x == 32.0f + star->trail[7].x);
    CHECK(vm->pos.y == 16.0f + star->trail[7].y);
    CHECK(vm->pos.z == 0.34f);
    CHECK(vm->scale_x == 1.3f && vm->scale_y == 1.3f);
    CHECK(GfxRecorder_QuadId(0) != GfxRecorder_QuadId(1));
    M_TearDown();
}

TEST(the_beams_draw_along_their_angles_turned_a_quarter)
{
    for (int32_t focused = 0; focused < 2; focused++) {
        M_SetUp("draw_beams", M_MARISA_B);
        M_StartBomb(focused != 0);
        M_Frame();
        g_Player.pos.x = 100.0f;
        M_Draw();
        const int32_t i = 2;
        const ANM_VM *const vm =
            focused != 0 ? &g_Bomb->parts[0].vms[i] : &g_Bomb->parts[i].vms[0];
        const float angle = focused != 0
            ? 0.62831855f * (float)i / 3.0f - MATH_PI + 1.2566371f
            : g_Bomb->parts[i].laser_angle;
        const float half = M_SPRITE_SIZE * vm->scale_y / 2.0f;
        CHECK(vm->pos.x == 32.0f + (100.0f + X87_Cos(angle) * half));
        CHECK(vm->pos.y == 16.0f + (M_START_Y + X87_Sin(angle) * half));
        CHECK(vm->rotation.z == Angle_AddNormalize(angle, MATH_HALF_PI));
        CHECK(vm->rotation_changed);
        M_TearDown();
    }
}

TEST(the_knives_draw_without_the_play_area_offset_unless_focused)
{
    for (int32_t focused = 0; focused < 2; focused++) {
        M_SetUp("draw_knives", M_SAKUYA_A);
        M_StartBomb(focused != 0);
        M_RunTo(focused != 0 ? 20 : 60);
        M_Draw();
        const BOMB_PART *const knife = &g_Bomb->parts[0];
        const ANM_VM *const vm = &knife->vms[0];
        const float x = focused != 0 ? 32.0f + knife->pos.x : knife->pos.x;
        const float y = focused != 0 ? 16.0f + knife->pos.y : knife->pos.y;
        CHECK(vm->pos.x == x && vm->pos.y == y && vm->pos.z == 0.0f);
        CHECK(vm->rotation.z == Angle_AddNormalize(knife->angle, MATH_HALF_PI));
        CHECK(vm->rotation_changed);
        M_TearDown();
    }
}

TEST(the_squares_draw_in_the_play_area_and_move_back)
{
    M_SetUp("draw_squares", M_SAKUYA_B);
    M_StartBomb(false);
    M_RunTo(30);
    fake_Playfield.area.x = 0.7f;
    M_Draw();
    const ANM_VM *const vm = &g_Bomb->parts[0].vms[0];
    CHECK(vm->pos.x == (64.0f + 0.7f) - 0.7f);
    CHECK(vm->pos.x != 64.0f);
    CHECK(vm->pos.y == 96.0f && vm->pos.z == 0.0f);
    M_TearDown();
}

TEST(a_private_square_draws_its_trail_fading_out)
{
    M_SetUp("draw_private_square", M_SAKUYA_B);
    M_StartBomb(true);
    g_Player.pos.x = 100.0f;
    g_Player.pos.y = 200.0f;
    M_RunTo(40);
    const BOMB_PART *const square = &g_Bomb->parts[0];
    const ANM_VM *const vm = &square->vms[0];
    const uint32_t color = vm->color;
    const int32_t alpha = (int32_t)(color >> 24);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 18);
    for (int32_t j = 0; j < 9; j++) {
        const int32_t k = j * 4 - 1;
        CHECK_EQ_INT(
            GfxRecorder_Quad(j)->vertices[0].color.alpha,
            j == 0 ? alpha : alpha - alpha * k / 32);
        CHECK(GfxRecorder_QuadId(j) != GfxRecorder_QuadId(j + 1));
    }
    CHECK(square->trail[31].x != square->pos.x);
    CHECK(vm->pos.x == 32.0f + square->trail[31].x);
    CHECK(vm->pos.y == 16.0f + square->trail[31].y);
    CHECK_EQ_INT(vm->color, color);
    M_TearDown();
}
