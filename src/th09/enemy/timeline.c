#include "th09/enemy/timeline.h"

#include "th09/enemy/pool.h"
#include "th09/game_time.h"
#include "th09/gui.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "stg/random.h"

#include <string.h>

#define M_PATH "enemy.ecl"
#define M_VERSION 0x900
#define M_HEADER_SIZE 8
#define M_ENTRY_HEADER_SIZE 8
#define M_ENTRY_ARG_WORDS 7
#define M_DELAY 200
#define M_PLAY_AREA_WIDTH 384.0f
#define M_ORDER_MIRRORED 0x80
#define M_ORDER_INDEX 0x7f

static ENEMY_TIMELINE m_Timelines[SIDE_SHARED];

const ENEMY_TIMELINE *const g_EnemyTimelines = m_Timelines;

// Holds the shared order: a timeline in the low seven bits, and whether
// it runs mirrored.
static uint8_t m_Order[ENEMY_TIMELINE_ORDER_COUNT];

static bool M_IsSpawn(const int16_t opcode)
{
    switch ((ENEMY_TIMELINE_OP)opcode) {
    case ENEMY_TIMELINE_SPAWN:
    case ENEMY_TIMELINE_SPAWN_ALSO:
    case ENEMY_TIMELINE_SPAWN_RANDOM:
    case ENEMY_TIMELINE_SPAWN_ANYWHERE:
    case ENEMY_TIMELINE_SPAWN_RANDOM_MIRRORED:
    case ENEMY_TIMELINE_SPAWN_ANYWHERE_MIRRORED:
    case ENEMY_TIMELINE_SPAWN_ITEMS:
    case ENEMY_TIMELINE_SPAWN_ITEMS_MIRRORED:
    case ENEMY_TIMELINE_SPAWN_AGAIN:
    case ENEMY_TIMELINE_SPAWN_LEAD:
        return true;
    default:
        return false;
    }
}

static bool M_HasItems(const int16_t opcode)
{
    return opcode == ENEMY_TIMELINE_SPAWN_ITEMS
        || opcode == ENEMY_TIMELINE_SPAWN_ITEMS_MIRRORED;
}

// Fills the arguments of entry from the words of the file, in the layout
// of its opcode.
static void M_ReadEntryArgs(
    READER *const args, ENEMY_TIMELINE_ENTRY *const entry)
{
    if (!M_IsSpawn(entry->opcode)) {
        entry->args.other.arg = Reader_ReadI32(args);
        entry->args.other.interrupt = Reader_ReadI32(args);
        return;
    }
    entry->args.spawn.sub = Reader_ReadI32(args);
    switch (entry->opcode) {
    case ENEMY_TIMELINE_SPAWN_RANDOM:
    case ENEMY_TIMELINE_SPAWN_RANDOM_MIRRORED:
        entry->args.spawn.pos.x = Reader_ReadF32(args);
        entry->args.spawn.x_max = Reader_ReadF32(args);
        entry->args.spawn.pos.y = Reader_ReadF32(args);
        break;
    case ENEMY_TIMELINE_SPAWN_ANYWHERE:
    case ENEMY_TIMELINE_SPAWN_ANYWHERE_MIRRORED:
        entry->args.spawn.pos.y = Reader_ReadF32(args);
        break;
    default:
        entry->args.spawn.pos.x = Reader_ReadF32(args);
        entry->args.spawn.pos.y = Reader_ReadF32(args);
        break;
    }
    entry->args.spawn.life = Reader_ReadI32(args);
    if (M_HasItems(entry->opcode)) {
        entry->args.spawn.item = -1;
        entry->args.spawn.point_items = Reader_ReadI32(args);
        entry->args.spawn.power_items = Reader_ReadI32(args);
    } else {
        entry->args.spawn.item = Reader_ReadI32(args);
    }
    entry->args.spawn.score = Reader_ReadI32(args);
}

// Reads the entry at the position into entry, and moves to the next one.
// An entry holds only the argument bytes that its size gives it; the others
// are zero. The terminator needs only its time.
static RESULT M_ReadEntry(
    READER *const reader, ENEMY_TIMELINE_ENTRY *const entry,
    const int16_t sub_count)
{
    const size_t start = Reader_Tell(reader);
    entry->time = Reader_ReadI32(reader);
    FAIL_IF(Reader_Failed(reader), "the timeline runs past the file");
    if (entry->time < 0) {
        return OK;
    }
    entry->opcode = Reader_ReadI16(reader);
    const uint8_t size = Reader_ReadU8(reader);
    entry->difficulty_mask = Reader_ReadU8(reader);
    FAIL_IF(
        Reader_Failed(reader) || size < M_ENTRY_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the timeline entry at 0x%zx runs past the file", start);
    uint8_t bytes[4 * M_ENTRY_ARG_WORDS] = {};
    Reader_ReadBytes(
        reader, bytes, MIN((size_t)size - M_ENTRY_HEADER_SIZE, sizeof(bytes)));
    READER args;
    Reader_OpenBuffer(&args, bytes, sizeof(bytes), nullptr);
    M_ReadEntryArgs(&args, entry);
    const int32_t sub = entry->args.spawn.sub;
    FAIL_IF(
        M_IsSpawn(entry->opcode) && (sub < 0 || sub >= sub_count),
        "the timeline entry at 0x%zx spawns subroutine %d", start, sub);
    Reader_Seek(reader, start + size);
    return OK;
}

static RESULT M_ParseTimeline(
    READER *const reader, const size_t offset, const int16_t sub_count,
    ENEMY_TIMELINE_ENTRY **const timeline)
{
    FAIL_IF(offset > Reader_Size(reader), "the timeline is past the file");
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ENEMY_TIMELINE_ENTRY entry;
    do {
        memset(&entry, 0, sizeof(entry));
        MUST(M_ReadEntry(reader, &entry, sub_count));
        count++;
    } while (entry.time >= 0);
    *timeline = Mem_AllocArrZ((size_t)count, sizeof(ENEMY_TIMELINE_ENTRY));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadEntry(reader, &(*timeline)[i], sub_count));
    }
    return OK;
}

static RESULT M_Parse(READER *const reader, ENEMY_TIMELINE *const timeline)
{
    const int32_t version = Reader_ReadI32(reader);
    const int16_t sub_count = Reader_ReadI16(reader);
    const int16_t count = Reader_ReadI16(reader);
    FAIL_IF(Reader_Failed(reader), "the header runs past the file");
    FAIL_IF(version != M_VERSION, "the file has version 0x%x", version);
    FAIL_IF(
        sub_count < 0 || count <= 0 || count > ENEMY_TIMELINE_COUNT,
        "the header gives %d subroutines and %d timelines", sub_count, count);
    timeline->count = count;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(reader, M_HEADER_SIZE + 4 * (size_t)i);
        const int32_t offset = Reader_ReadI32(reader);
        FAIL_IF(
            Reader_Failed(reader) || offset < 0,
            "the timeline table runs past the file");
        MUST(
            M_ParseTimeline(
                reader, (size_t)offset, sub_count, &timeline->timelines[i]),
            "timeline %d", i);
    }
    return OK;
}

// Starts the timeline that the next entry of the order names.
static void M_StartNext(ENEMY_TIMELINE *const timeline)
{
    const uint8_t order = m_Order[timeline->order_index++];
    timeline->mirrored = (order & M_ORDER_MIRRORED) != 0;
    timeline->entries = timeline->timelines[order & M_ORDER_INDEX];
    timeline->index = 0;
    Timer_Set(&timeline->time, 0);
}

RESULT EnemyTimeline_Load(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    EnemyTimeline_Free(side);
    ENEMY_TIMELINE *const timeline = &m_Timelines[side];
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), M_PATH, VFS_IN_MEMORY, &reader), M_PATH);
    const RESULT result = M_Parse(&reader, timeline);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        EnemyTimeline_Free(side);
        return Result_Prefix(result, M_PATH);
    }
    if (side == SIDE_P1) {
        EnemyTimeline_Shuffle();
    }
    // The first timeline takes no mirror from the order.
    timeline->entries =
        timeline->timelines[m_Order[timeline->order_index++] & M_ORDER_INDEX];
    Timer_Set(&timeline->delay, M_DELAY);
    return OK;
}

void EnemyTimeline_Free(const SIDE_ID side)
{
    ENEMY_TIMELINE *const timeline = &m_Timelines[side];
    for (int32_t i = 0; i < ENEMY_TIMELINE_COUNT; i++) {
        Mem_Free(timeline->timelines[i]);
    }
    memset(timeline, 0, sizeof(*timeline));
    for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
        timeline->signals[i] = -1;
    }
}

void EnemyTimeline_Shuffle(void)
{
    const uint32_t count = (uint32_t)m_Timelines[SIDE_P1].count;
    for (int32_t i = 0; i < ENEMY_TIMELINE_ORDER_COUNT; i++) {
        m_Order[i] = (uint8_t)Random_U32InRange(count);
        m_Order[i] |= (uint8_t)(Random_U32InRange(2) << 7);
    }
}

void EnemyTimeline_Reset(const SIDE_ID side)
{
    ENEMY_TIMELINE *const timeline = &m_Timelines[side];
    if (side == SIDE_P1) {
        EnemyTimeline_Shuffle();
    }
    // A round starts the order's first timeline with the mirror the last
    // one left.
    timeline->order_index = 0;
    timeline->entries = timeline->timelines[m_Order[0] & M_ORDER_INDEX];
    timeline->index = 0;
    Timer_Set(&timeline->delay, M_DELAY);
    Timer_Set(&timeline->time, 0);
}

static void M_Spawn(
    const SIDE_ID side, const ENEMY_TIMELINE_ENTRY *const entry, VEC3 pos,
    const bool mirrored)
{
    const bool items = M_HasItems(entry->opcode);
    pos.z = 0.0f;
    ENEMY *const enemy = EnemyPool_Spawn(
        side, ECL_FILE_ENEMY, entry->args.spawn.sub, pos,
        entry->args.spawn.life, entry->args.spawn.item, entry->args.spawn.score,
        mirrored);
    if (items) {
        enemy->death.point_items = entry->args.spawn.point_items;
        enemy->death.power_items = entry->args.spawn.power_items;
    }
    if (entry->opcode == ENEMY_TIMELINE_SPAWN_LEAD) {
        enemy->flags.lead = true;
    }
}

// Waits for signal, and takes every copy of it. Returns whether it waits.
static bool M_WaitSignal(ENEMY_TIMELINE *const timeline, const int32_t signal)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
        if (timeline->signals[i] == signal) {
            count++;
            timeline->signals[i] = -1;
        }
    }
    return count == 0;
}

// Runs one entry of side's timeline on its frame. Returns whether the
// timeline waits at the entry.
static bool M_RunEntry(
    const SIDE_ID side, ENEMY_TIMELINE *const timeline,
    const ENEMY_TIMELINE_ENTRY *const entry)
{
    VEC3 pos = entry->args.spawn.pos;
    const int32_t arg = entry->args.other.arg;
    switch ((ENEMY_TIMELINE_OP)entry->opcode) {
    case ENEMY_TIMELINE_OPEN_CONTINUE:
        // session: mark the continue menu as open.
        return false;
    case ENEMY_TIMELINE_SPAWN:
    case ENEMY_TIMELINE_SPAWN_ALSO:
    case ENEMY_TIMELINE_SPAWN_AGAIN:
    case ENEMY_TIMELINE_SPAWN_LEAD:
        M_Spawn(side, entry, pos, timeline->mirrored);
        return false;
    case ENEMY_TIMELINE_SPAWN_ITEMS_MIRRORED:
        timeline->mirrored = true;
        [[fallthrough]];
    case ENEMY_TIMELINE_SPAWN_ITEMS:
        M_Spawn(side, entry, pos, timeline->mirrored);
        return false;
    case ENEMY_TIMELINE_SPAWN_RANDOM_MIRRORED:
        timeline->mirrored = true;
        [[fallthrough]];
    case ENEMY_TIMELINE_SPAWN_RANDOM:
        pos.x = Random_F32InRange(entry->args.spawn.x_max - pos.x) + pos.x;
        M_Spawn(side, entry, pos, timeline->mirrored);
        return false;
    case ENEMY_TIMELINE_SPAWN_ANYWHERE_MIRRORED:
        timeline->mirrored = true;
        [[fallthrough]];
    case ENEMY_TIMELINE_SPAWN_ANYWHERE:
        pos.x = Random_F32InRange(M_PLAY_AREA_WIDTH);
        M_Spawn(side, entry, pos, timeline->mirrored);
        return false;
    case ENEMY_TIMELINE_INTERRUPT_BOSS:
        EnemyPool_InterruptBoss(
            side, arg, (int16_t)entry->args.other.interrupt);
        return false;
    case ENEMY_TIMELINE_WAIT_BOSS: {
        const ENEMY *const boss = g_EnemyPools[side].bosses[arg];
        return boss != nullptr && boss->flags.active;
    }
    case ENEMY_TIMELINE_WAIT_SIGNAL:
        return M_WaitSignal(timeline, arg);
    case ENEMY_TIMELINE_SIGNAL:
        for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
            if (timeline->signals[i] < 0) {
                timeline->signals[i] = arg;
            }
        }
        return false;
    }
    return false;
}

// Runs the entries due on this frame and skips the ones whose frame has
// passed. Clears entries once the timeline ends.
static void M_Run(const SIDE_ID side, ENEMY_TIMELINE *const timeline)
{
    if (Gui_IsMsgRunning()) {
        return;
    }
    if (Timer_GetFloat(&timeline->delay) > 0.0f) {
        Timer_SubAt(&timeline->delay, 1, GameTime_GetSpeed());
        return;
    }
    TIMER *const time = &timeline->time;
    while (true) {
        const ENEMY_TIMELINE_ENTRY *const entry =
            &timeline->entries[timeline->index];
        if (entry->time < 0) {
            timeline->entries = nullptr;
            Timer_Set(time, 0);
            return;
        }
        if (time->current == entry->time) {
            if ((entry->difficulty_mask & ECL_DIFFICULTY_MASK) != 0
                && M_RunEntry(side, timeline, entry)) {
                Timer_SubAt(time, 1, GameTime_GetSpeed());
                break;
            }
        } else if (time->current < entry->time) {
            break;
        }
        timeline->index++;
    }
    // session: timeline_speed stays 1, so the timelines tick as frames.
    Timer_AddAt(time, 1, GameTime_GetSpeed());
}

void EnemyTimeline_Update(const SIDE_ID side, const bool may_start)
{
    ENEMY_TIMELINE *const timeline = &m_Timelines[side];
    if (timeline->entries != nullptr) {
        M_Run(side, timeline);
    } else if (may_start) {
        M_StartNext(timeline);
    }
}
