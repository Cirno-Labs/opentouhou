#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/enemy.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE 3
#define M_SUB_COUNT 8
#define M_SPRITE_OP 3
#define M_END_OP -1

static char *m_Directory;

// Whether the test registered the players and the effect pools.
static bool m_Full;

// Shows M_SPRITE until frame 1000.
static ANM_INSTR m_LongInstrs[] = {
    INSTR(M_SPRITE_OP, 0, { .i = M_SPRITE }),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };

// The sprite that the stubbed scripts would give an enemy.
static const ANM_SPRITE m_Sprite = {
    .width = 32.0f,
    .height = 32.0f,
    .scale_x = 1.0f,
    .scale_y = 1.0f,
};

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static void M_Start(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static PLAYER_INPUT M_Control([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) {};
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};

// Appends value to the file being built at *at.
static void M_Put(
    uint8_t *const file, size_t *const at, const void *value, size_t size)
{
    memcpy(&file[*at], value, size);
    *at += size;
}

static void M_PutI32(uint8_t *const file, size_t *const at, const int32_t value)
{
    M_Put(file, at, &value, sizeof(value));
}

static void M_PutF32(uint8_t *const file, size_t *const at, const float value)
{
    M_Put(file, at, &value, sizeof(value));
}

// Writes enemy.ecl of version: M_SUB_COUNT empty subroutines, and one
// timeline that spawns an enemy anywhere at y 32 on frame 0. Writes each
// character's empty plXX.ecl too.
static void M_WriteEcl(const int32_t version)
{
    uint8_t file[128] = {};
    size_t at = 0;
    const int16_t counts[2] = { M_SUB_COUNT, 1 };
    const int32_t timeline = 12 + 4 * M_SUB_COUNT;
    M_PutI32(file, &at, version);
    M_Put(file, &at, counts, sizeof(counts));
    M_PutI32(file, &at, timeline);
    for (int32_t i = 0; i < M_SUB_COUNT; i++) {
        M_PutI32(file, &at, timeline + 32); // the subroutines' end
    }
    const int16_t opcode = ENEMY_TIMELINE_SPAWN_ANYWHERE;
    const uint8_t size_mask[2] = { 28, 0xff };
    M_PutI32(file, &at, 0);
    M_Put(file, &at, &opcode, sizeof(opcode));
    M_Put(file, &at, size_mask, sizeof(size_mask));
    M_PutI32(file, &at, 0); // sub
    M_PutF32(file, &at, 32.0f); // y
    M_PutI32(file, &at, 10); // life
    M_PutI32(file, &at, 0); // item
    M_PutI32(file, &at, 100); // score
    M_PutI32(file, &at, -1);
    M_PutI32(file, &at, -1); // the subroutines' end
    CHECK(at <= sizeof(file));
    Th09Data_WriteFile(m_Directory, "enemy.ecl", file, at);
    const int32_t character[2] = { 0x900, 0 };
    for (int32_t i = 0; i < 16; i++) {
        const char *const path = g_PlayerCharacters[i]->ecl_path;
        Th09Data_WriteFile(m_Directory, path, character, sizeof(character));
    }
}

static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "enemy1.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "etama.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "pl00.anm");
    Th09Data_WriteSht(m_Directory, "pl00.sht");
}

static void M_Setup(const char *const case_name, const int32_t version)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Gui_FreeMsg(); // no dialogue holds the timelines
    m_Directory = TestDir_Prepare(case_name);
    M_WriteEcl(version);
    M_WriteAnm();
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    m_Full = false;
}

// Registers both players as Reimu, every effect pool with a script that
// runs for 1000 frames at each effect script number, and both enemy
// pools.
static void M_RegisterAll(void)
{
    m_Full = true;
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
        CHECK(Result_Log(Player_Register(side, &m_Idle), LOG_LEVEL_ERROR));
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
        CHECK(Result_Log(EffectPool_Register(side), LOG_LEVEL_ERROR));
    }
    const ANM_SPRITE sprite = {
        .slot = ANM_SLOT_BULLET,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    for (int32_t i = 0; i < 64; i++) {
        Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + i, &m_Long);
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(EnemyPool_Register(side), LOG_LEVEL_ERROR));
    }
}

// Spawns an enemy of side at pos with life, and gives it the sprite that
// its script would.
static ENEMY *M_SpawnShown(
    const SIDE_ID side, const VEC3 pos, const int32_t life)
{
    ENEMY *const enemy =
        EnemyPool_Spawn(side, ECL_FILE_ENEMY, 0, pos, life, 0, 100, false);
    enemy->vm.sprite_data = &m_Sprite;
    return enemy;
}

static void M_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        EnemyPool_Remove(side);
        if (m_Full) {
            Player_Remove(side);
        }
    }
    for (SIDE_ID side = SIDE_P1; m_Full && side < SIDE_COUNT; side++) {
        EffectPool_Remove(side);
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
    M_Setup("register", 0x900);
    CHECK(IS_OK(EnemyPool_Register(SIDE_P2)));
    CHECK(IS_OK(EnemyPool_Register(SIDE_P1)));
    const CHAIN_ELEM *const calc = ChainProbe_GetCalc()->next;
    CHECK_EQ_INT(calc->priority, 0xa);
    CHECK_EQ_INT(calc->next->priority, 0xb);
    CHECK(calc->next->next == nullptr);
    const CHAIN_ELEM *draw = ChainProbe_GetDraw()->next;
    const int16_t draws[] = { 0xa, 0xb, 0x11, 0x12 };
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(draw->priority, draws[i]);
        draw = draw->next;
    }
    CHECK(draw == nullptr);
    // After the 200 frames of delay, P1's timeline draws its x first.
    Random_Seed(7);
    const float p1_x = Random_F32InRange(384.0f);
    const float p2_x = Random_F32InRange(384.0f);
    Random_Seed(7);
    M_Run(200);
    CHECK_EQ_INT(g_EnemyPools[SIDE_P1].enemies[0].flags.active, false);
    M_Run(1);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const ENEMY *const enemy = &g_EnemyPools[side].enemies[0];
        CHECK(enemy->flags.active);
        CHECK(enemy->move.pos.x == (side == SIDE_P1 ? p1_x : p2_x));
        CHECK(enemy->move.pos.y == 32.0f);
        CHECK_EQ_INT(enemy->life, 10);
        CHECK_EQ_INT(enemy->max_life, 10);
        CHECK(enemy->side == side);
    }
    M_Teardown();
}

TEST(a_file_of_another_version_fails_the_register)
{
    M_Setup("version", 0x800);
    CHECK(!IS_OK(EnemyPool_Register(SIDE_P1)));
    M_Teardown();
}

TEST(a_full_side_hands_out_its_spare)
{
    M_Setup("spare", 0x900);
    CHECK(IS_OK(EnemyPool_Register(SIDE_P1)));
    const VEC3 pos = { 1.0f, 2.0f, 0.0f };
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy =
            EnemyPool_Spawn(SIDE_P1, ECL_FILE_ENEMY, 0, pos, -1, 0, -1, true);
        CHECK_EQ_INT(enemy->index, i);
        CHECK(enemy->move.pos.x == -1.0f);
        CHECK(!g_EnemyPools[SIDE_P1].spawn_failed);
    }
    const ENEMY *const spare =
        EnemyPool_Spawn(SIDE_P1, ECL_FILE_ENEMY, 0, pos, -1, 0, -1, false);
    CHECK(spare == &g_EnemyPools[SIDE_P1].enemies[ENEMY_COUNT]);
    CHECK(g_EnemyPools[SIDE_P1].spawn_failed);
    M_Teardown();
}

TEST(spirits_land_until_a_side_holds_ten)
{
    M_Setup("spirits", 0x900);
    CHECK(IS_OK(EnemyPool_Register(SIDE_P1)));
    const VEC3 pos = { 0.0f, 64.0f, 0.0f };
    for (int32_t i = 0; i < 12; i++) {
        EnemyPool_SpawnSpirit(SIDE_P1, 1, 2, pos, 0.25f);
        M_Run(1);
    }
    CHECK_EQ_INT(g_EnemyPools[SIDE_P1].spirit_count, 10);
    const ENEMY *const spirit = &g_EnemyPools[SIDE_P1].enemies[0];
    CHECK_EQ_INT(spirit->flags.spirit, 2);
    CHECK_EQ_INT(spirit->life, 0x14);
    CHECK(spirit->move.acceleration == 0.25f);
    CHECK(EnemyPool_FindAttack(SIDE_P1, 3) == nullptr);
    M_Teardown();
}

TEST(a_damage_area_wears_an_enemy_down_and_its_death_scores_the_kill)
{
    M_Setup("damage", 0x900);
    M_RegisterAll();
    const VEC3 at = { 0.0f, 100.0f, 0.0f };
    const ENEMY *const enemy = M_SpawnShown(SIDE_P1, at, 30);
    const ENEMY *const other = M_SpawnShown(SIDE_P2, at, 30);
    Player_AddArea(SIDE_P1, PLAYER_AREA_DAMAGE, at, 64.0f, 64.0f, 12, 99, 0);
    M_Run(1);
    CHECK_EQ_INT(enemy->life, 18);
    CHECK_EQ_INT(enemy->last_damage, 12);
    CHECK(enemy->flags.on_screen);
    M_Run(1);
    CHECK_EQ_INT(enemy->life, 6);
    CHECK_EQ_INT(g_Players[SIDE_P1].combo.kills, 0);
    const int32_t areas = g_Players[SIDE_P1].areas.active_count;
    M_Run(1);
    CHECK(!enemy->flags.active);
    CHECK_EQ_INT(enemy->life, 0);
    CHECK_EQ_INT(g_Players[SIDE_P1].combo.kills, 1);
    // The death clears around it with a send area.
    CHECK_EQ_INT(g_Players[SIDE_P1].areas.active_count, areas + 1);
    CHECK(other->flags.active);
    CHECK_EQ_INT(other->life, 30);
    CHECK_EQ_INT(g_Players[SIDE_P2].combo.kills, 0);
    M_Teardown();
}

TEST(a_spirit_killed_without_spell_damage_sends_the_next_level_across)
{
    M_Setup("spirit", 0x900);
    M_RegisterAll();
    const VEC3 at = { 0.0f, 100.0f, 0.0f };
    ENEMY *const spirit = M_SpawnShown(SIDE_P1, at, 20);
    spirit->flags.spirit = 1;
    Player_AddArea(SIDE_P1, PLAYER_AREA_DAMAGE, at, 64.0f, 64.0f, 6, 99, 0);
    // Spirits take four times the damage that is not bullets'.
    M_Run(2);
    CHECK(!spirit->flags.active);
    CHECK_EQ_INT(g_Players[SIDE_P1].combo.kills, 1);
    // The spirit flies 60 to 160 frames, then lands on P2 a level up.
    const ENEMY *landed = nullptr;
    for (int32_t i = 0; i < 170 && landed == nullptr; i++) {
        M_Run(1);
        const ENEMY *const first = &g_EnemyPools[SIDE_P2].enemies[0];
        landed = first->flags.active ? first : nullptr;
    }
    CHECK(landed != nullptr);
    CHECK_EQ_INT(landed->flags.spirit, 2);
    CHECK_EQ_INT(landed->life, 0x14);
    CHECK_EQ_INT(landed->score, 1000);
    CHECK_EQ_INT(g_EnemyPools[SIDE_P1].enemies[1].flags.active, false);
    M_Teardown();
}

TEST(resetting_a_side_ends_its_enemies_and_restarts_its_timeline)
{
    M_Setup("reset", 0x900);
    CHECK(IS_OK(EnemyPool_Register(SIDE_P1)));
    CHECK(IS_OK(EnemyPool_Register(SIDE_P2)));
    const VEC3 pos = { 0.0f, 50.0f, 0.0f };
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        EnemyPool_Spawn(side, ECL_FILE_ENEMY, 0, pos, -1, 0, -1, false);
        EnemyPool_Spawn(side, ECL_FILE_ENEMY, 0, pos, -1, 0, -1, false);
    }
    M_Run(5);
    const int32_t generated = g_Random->generated;
    EnemyPool_Reset(SIDE_P1);
    CHECK(g_Random->generated > generated);
    for (int32_t i = 0; i < 2; i++) {
        CHECK(!g_EnemyPools[SIDE_P1].enemies[i].flags.active);
        CHECK(g_EnemyPools[SIDE_P2].enemies[i].flags.active);
    }
    const ENEMY_TIMELINE *const p1 = &g_EnemyTimelines[SIDE_P1];
    CHECK_EQ_INT(p1->delay.current, 200);
    CHECK_EQ_INT(p1->time.current, 0);
    CHECK_EQ_INT(p1->order_index, 0);
    CHECK(p1->entries == p1->timelines[0]);
    CHECK_EQ_INT(g_EnemyTimelines[SIDE_P2].delay.current, 195);
    // The new round spawns after its 200 frames again.
    M_Run(200);
    CHECK(!g_EnemyPools[SIDE_P1].enemies[0].flags.active);
    M_Run(1);
    CHECK(g_EnemyPools[SIDE_P1].enemies[0].flags.active);
    M_Teardown();
}
