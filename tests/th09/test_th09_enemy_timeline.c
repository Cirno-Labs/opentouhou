#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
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

#define M_ENTRY_SIZE 36
#define M_END { .time = -1 }

// Holds an entry as the file stores it: its arguments as 7 raw words.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint32_t words[7];
} M_ENTRY;

// Holds a timeline: its entries, the last of them M_END.
typedef struct {
    const M_ENTRY *entries;
    int32_t count;
} M_TIMELINE;

static char *m_Directory;

static uint32_t M_Float(const float value)
{
    uint32_t word = 0;
    memcpy(&word, &value, sizeof(word));
    return word;
}

// Returns an entry that spawns subroutine 0 at x, y 32 on frame time.
static M_ENTRY M_Spawn(const int32_t time, const float x)
{
    return (M_ENTRY) {
        .time = time,
        .opcode = ENEMY_TIMELINE_SPAWN,
        .words = { 0, M_Float(x), M_Float(32.0f), 10, 0, 100 },
    };
}

static M_ENTRY M_Other(
    const int32_t time, const ENEMY_TIMELINE_OP opcode, const int32_t arg)
{
    return (M_ENTRY) {
        .time = time,
        .opcode = (int16_t)opcode,
        .words = { (uint32_t)arg },
    };
}

static void M_Put(
    uint8_t *const file, size_t *const at, const void *value, size_t size)
{
    memcpy(&file[*at], value, size);
    *at += size;
}

// Writes enemy.ecl with the timelines and one empty subroutine, and each
// character's empty plXX.ecl.
static void M_WriteEcl(const M_TIMELINE *const timelines, const int16_t count)
{
    static uint8_t file[0x2000];
    size_t at = 0;
    const int32_t version = 0x900;
    const int16_t subs = 1;
    M_Put(file, &at, &version, sizeof(version));
    M_Put(file, &at, &subs, sizeof(subs));
    M_Put(file, &at, &count, sizeof(count));
    int32_t offset = 8 + 4 * (count + 1);
    for (int16_t i = 0; i < count; i++) {
        M_Put(file, &at, &offset, sizeof(offset));
        offset += M_ENTRY_SIZE * (timelines[i].count - 1) + 4;
    }
    const int32_t sub = offset; // after the timelines
    M_Put(file, &at, &sub, sizeof(sub));
    for (int16_t i = 0; i < count; i++) {
        for (int32_t j = 0; j < timelines[i].count; j++) {
            const M_ENTRY *const entry = &timelines[i].entries[j];
            M_Put(file, &at, &entry->time, sizeof(entry->time));
            if (entry->time < 0) {
                break;
            }
            const uint8_t size_mask[2] = { M_ENTRY_SIZE, 0xff };
            M_Put(file, &at, &entry->opcode, sizeof(entry->opcode));
            M_Put(file, &at, size_mask, sizeof(size_mask));
            M_Put(file, &at, entry->words, sizeof(entry->words));
        }
    }
    const int32_t end = -1;
    M_Put(file, &at, &end, sizeof(end));
    CHECK(at <= sizeof(file));
    Th09Data_WriteFile(m_Directory, "enemy.ecl", file, at);
    const int32_t character[2] = { 0x900, 0 };
    for (int32_t i = 0; i < 16; i++) {
        const char *const path = g_PlayerCharacters[i]->ecl_path;
        Th09Data_WriteFile(m_Directory, path, character, sizeof(character));
    }
}

static void M_Setup(
    const char *const case_name, const M_TIMELINE *const timelines,
    const int16_t count)
{
    Playfield_Reset();
    GameTime_Resume();
    Session_Reset();
    Gui_FreeMsg(); // no dialogue holds the timelines
    m_Directory = TestDir_Prepare(case_name);
    M_WriteEcl(timelines, count);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "enemy1.anm");
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
}

// Registers both sides' pools, which load the timelines.
static void M_Register(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(EnemyPool_Register(side), LOG_LEVEL_ERROR));
    }
}

static void M_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        EnemyPool_Remove(side);
        EnemyTimeline_Free(side);
    }
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
}

// Returns the timeline of side that runs, or -1 for none.
static int32_t M_Running(const SIDE_ID side)
{
    const ENEMY_TIMELINE *const timeline = &g_EnemyTimelines[side];
    for (int32_t i = 0; i < timeline->count; i++) {
        if (timeline->entries == timeline->timelines[i]) {
            return i;
        }
    }
    return -1;
}

static int32_t M_CountActive(const SIDE_ID side)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        count += g_EnemyPools[side].enemies[i].flags.active ? 1 : 0;
    }
    return count;
}

TEST(the_first_timeline_waits_200_frames_then_runs_its_entries_on_time)
{
    const M_ENTRY entries[] = { M_Spawn(0, 20.0f), M_Spawn(3, 40.0f), M_END };
    const M_TIMELINE timeline = { entries, 3 };
    M_Setup("wait", &timeline, 1);
    M_Register();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK_EQ_INT(g_EnemyTimelines[side].delay.current, 200);
        CHECK(!g_EnemyTimelines[side].mirrored);
    }
    M_Run(200);
    CHECK_EQ_INT(M_CountActive(SIDE_P1), 0);
    M_Run(1);
    CHECK_EQ_INT(M_CountActive(SIDE_P1), 1);
    // The first timeline takes no mirror from the order.
    CHECK(g_EnemyPools[SIDE_P2].enemies[0].move.pos.x == 20.0f);
    M_Run(2);
    CHECK_EQ_INT(M_CountActive(SIDE_P1), 1);
    M_Run(1);
    CHECK_EQ_INT(M_CountActive(SIDE_P1), 2);
    CHECK(g_EnemyPools[SIDE_P1].enemies[1].move.pos.x == 40.0f);
    // Its end stops it in the same frame; the next frame starts the next
    // of the order.
    CHECK(g_EnemyTimelines[SIDE_P1].entries == nullptr);
    M_Run(1);
    CHECK(g_EnemyTimelines[SIDE_P1].entries != nullptr);
    CHECK_EQ_INT(g_EnemyTimelines[SIDE_P1].order_index, 2);
    M_Teardown();
}

TEST(p1s_load_draws_the_256_entries_of_the_order_and_p2_takes_the_same)
{
    const M_ENTRY entries[] = { M_END };
    const M_TIMELINE timelines[3] = {
        { entries, 1 },
        { entries, 1 },
        { entries, 1 },
    };
    M_Setup("order", timelines, 3);
    // The order: per entry, a timeline of 3 and a mirror bit.
    Random_Seed(11);
    int32_t indices[ENEMY_TIMELINE_ORDER_COUNT];
    bool mirrors[ENEMY_TIMELINE_ORDER_COUNT];
    for (int32_t i = 0; i < ENEMY_TIMELINE_ORDER_COUNT; i++) {
        indices[i] = (int32_t)Random_U32InRange(3);
        mirrors[i] = Random_U32InRange(2) != 0;
    }
    const uint32_t after = Random_U32();
    Random_Seed(11);
    CHECK(Result_Log(EnemyTimeline_Load(SIDE_P1), LOG_LEVEL_ERROR));
    const int32_t generated = g_Random->generated;
    CHECK(Result_Log(EnemyTimeline_Load(SIDE_P2), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Random->generated, generated);
    CHECK(Random_U32() == after);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK_EQ_INT(g_EnemyTimelines[side].count, 3);
        CHECK_EQ_INT(M_Running(side), indices[0]);
        CHECK_EQ_INT(g_EnemyTimelines[side].order_index, 1);
    }
    // Each timeline here ends at once: the side walks the order, a frame
    // to end one and a frame to start the next, then wraps around.
    for (int32_t i = 0; i < 200; i++) {
        EnemyTimeline_Update(SIDE_P1, true);
    }
    for (int32_t i = 1; i <= ENEMY_TIMELINE_ORDER_COUNT; i++) {
        EnemyTimeline_Update(SIDE_P1, true);
        CHECK(g_EnemyTimelines[SIDE_P1].entries == nullptr);
        // A side that may not start waits between two timelines.
        EnemyTimeline_Update(SIDE_P1, false);
        CHECK(g_EnemyTimelines[SIDE_P1].entries == nullptr);
        EnemyTimeline_Update(SIDE_P1, true);
        const int32_t at = i % ENEMY_TIMELINE_ORDER_COUNT;
        CHECK_EQ_INT(M_Running(SIDE_P1), indices[at]);
        CHECK(g_EnemyTimelines[SIDE_P1].mirrored == mirrors[at]);
    }
    CHECK_EQ_INT(g_EnemyTimelines[SIDE_P1].order_index, 1);
    // P2 has not moved.
    CHECK_EQ_INT(g_EnemyTimelines[SIDE_P2].delay.current, 200);
    M_Teardown();
}

TEST(a_mirrored_spawn_mirrors_it_and_the_rest_of_the_timeline)
{
    M_ENTRY mirrored = M_Spawn(1, 0.0f);
    mirrored.opcode = ENEMY_TIMELINE_SPAWN_ITEMS_MIRRORED;
    mirrored.words[1] = M_Float(30.0f);
    mirrored.words[3] = 12; // life
    mirrored.words[4] = 2; // point items
    mirrored.words[5] = 3; // power items
    mirrored.words[6] = 500; // score
    const M_ENTRY entries[] = {
        M_Spawn(0, 30.0f),
        mirrored,
        M_Spawn(2, 50.0f),
        M_END,
    };
    const M_TIMELINE timeline = { entries, 4 };
    M_Setup("mirror", &timeline, 1);
    M_Register();
    M_Run(203);
    const ENEMY *const enemies = g_EnemyPools[SIDE_P1].enemies;
    CHECK(enemies[0].move.pos.x == 30.0f);
    CHECK(!enemies[0].flags.mirrored);
    CHECK(enemies[1].move.pos.x == -30.0f);
    CHECK(enemies[1].flags.mirrored);
    CHECK_EQ_INT(enemies[1].life, 12);
    CHECK_EQ_INT(enemies[1].score, 500);
    CHECK_EQ_INT(enemies[1].death.item, -1);
    CHECK_EQ_INT(enemies[1].death.point_items, 2);
    CHECK_EQ_INT(enemies[1].death.power_items, 3);
    CHECK(enemies[2].move.pos.x == -50.0f);
    CHECK(enemies[2].flags.mirrored);
    CHECK(g_EnemyTimelines[SIDE_P1].mirrored);
    M_Teardown();
}

TEST(a_signal_fills_the_free_slots_and_a_wait_takes_every_copy)
{
    const M_ENTRY entries[] = {
        M_Other(0, ENEMY_TIMELINE_SIGNAL, 5),
        M_Other(0, ENEMY_TIMELINE_WAIT_SIGNAL, 5),
        M_Spawn(0, 0.0f),
        M_Other(0, ENEMY_TIMELINE_SIGNAL, 6),
        M_Other(1, ENEMY_TIMELINE_WAIT_SIGNAL, 5),
        M_Spawn(1, 0.0f),
        M_END,
    };
    const M_TIMELINE timeline = { entries, 7 };
    M_Setup("signal", &timeline, 1);
    M_Register();
    M_Run(201);
    const ENEMY_TIMELINE *const p1 = &g_EnemyTimelines[SIDE_P1];
    CHECK_EQ_INT(M_CountActive(SIDE_P1), 1);
    for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
        CHECK_EQ_INT(p1->signals[i], 6);
    }
    // The second wait finds no 5 and holds the timeline at frame 1.
    M_Run(10);
    CHECK_EQ_INT(M_CountActive(SIDE_P1), 1);
    CHECK_EQ_INT(p1->time.current, 1);
    CHECK_EQ_INT(p1->index, 4);
    M_Teardown();
}
