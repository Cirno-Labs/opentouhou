#include "th08/enemy/ecl/file.h"

#include "th08/enemy/pool.h"
#include "th08/saves.h"
#include "th08/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_VERSION 0x800
#define M_SUB_TABLE 0x48
#define M_INSTR_HEADER_SIZE 12
#define M_END_TIME -1
#define M_TIMELINE_HEADER_SIZE 8
#define M_TIMELINE_ARG_WORDS 7
#define M_CURVE_COUNT 8
#define M_INTERRUPT_COUNT 0x20
#define M_LIFE_CALLBACK_COUNT 4

// Places one text of opcode 122: its first word, its size and its key.
typedef struct {
    int32_t word;
    size_t size;
    uint8_t key;
} M_TEXT;

static const char *const m_Paths[STAGE_COUNT] = {
    [STAGE_1] = "ecldata1.ecl",     [STAGE_2] = "ecldata2.ecl",
    [STAGE_3] = "ecldata3.ecl",     [STAGE_4A] = "ecldata4a.ecl",
    [STAGE_4B] = "ecldata4b.ecl",   [STAGE_5] = "ecldata5.ecl",
    [STAGE_6A] = "ecldata6.ecl",    [STAGE_6B] = "ecldata7.ecl",
    [STAGE_EXTRA] = "ecldata8.ecl",
};

static const char *const m_PracticePaths[STAGE_COUNT] = {
    [STAGE_1] = "ecldata1sp.ecl",     [STAGE_2] = "ecldata2sp.ecl",
    [STAGE_3] = "ecldata3sp.ecl",     [STAGE_4A] = "ecldata4asp.ecl",
    [STAGE_4B] = "ecldata4bsp.ecl",   [STAGE_5] = "ecldata5sp.ecl",
    [STAGE_6A] = "ecldata6sp.ecl",    [STAGE_6B] = "ecldata7sp.ecl",
    [STAGE_EXTRA] = "ecldata8sp.ecl",
};

// Holds the file of each Last Word, from SPELL_CARD_FIRST_LAST_WORD on.
static const char *const
    m_LastWordPaths[SPELL_CARD_COUNT - SPELL_CARD_FIRST_LAST_WORD] = {
        "ecldata1sp.ecl",  "ecldata2sp.ecl",  "ecldata3sp.ecl",
        "ecldata5sp.ecl",  "ecldata6sp.ecl",  "ecldata7sp.ecl",
        "ecldata8sp.ecl",  "ecldata5sp.ecl",  "ecldata8sp.ecl",
        "ecldata4asp.ecl", "ecldata4bsp.ecl", "ecldata_sk.ecl",
        "ecldata_ym.ecl",  "ecldata_al.ecl",  "ecldata_rm.ecl",
        "ecldata_yy.ecl",  "ecldata_yk.ecl",
    };

// Holds the number of argument words that each opcode reads, ten opcodes
// to a row.
// clang-format off
static const uint8_t m_WordsRead[ECL_OP_COUNT] = {
     0,  0,  1,  0,  2,  3,  2,  2,  2,  2,
     2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     1,  1,  2,  2,  5,  4,  8,  1,  4,  5,
     4,  4,  4,  4,  4,  4,  4,  4,  4,  4,
     4,  4,  1,  0,  1,  1,  6,  2,  1,  1,
     6,  2,  0,  2,  4,  2,  4,  3,  2,  4,
     1,  1,  7,  4,  3,  4,  0,  2,  2,  1,
     1,  1,  1,  1,  0,  0,  3,  3,  2,  2,
     6,  6,  6,  7,  7,  0,  8,  8,  8,  8,
     8,  8,  8,  8,  8,  1,  1,  0,  0,  0,
     2,  7,  0,  2, 13, 13,  1,  2,  2,  4,
     1,  1, 58,  0,  1,  1,  2,  1,  5,  1,
     1,  1,  1,  3,  2,  2,  2,  2,  1,  3,
     6,  1,  1,  1,  2,  1,  1,  1,  1,  1,
     2,  1,  6,  0,  0,  1,  1,  4,  4,  1,
     1,  1,  0,  1,  4,  1,  4,  2,  1,  1,
     2,  2,  3,  1,  1,  1,  0,  1,  3,  0,
     0,  0,  1,  1,  1,
};
// clang-format on

// Holds the texts of opcode 122 in the order of the fields of ECL_INSTR.
static const M_TEXT m_Texts[4] = {
    { 2, 48, 0xaa },
    { 14, 48, 0xbb },
    { 26, 64, 0xdd },
    { 42, 64, 0xee },
};

static ECL_SUB *m_Subs;
static int32_t m_SubCount;
static ECL_TIMELINE_ENTRY *m_Timelines[ECL_TIMELINE_COUNT];
static int32_t m_TimelineCount;

static bool M_IsJump(const int16_t opcode)
{
    return opcode == ECL_OP_JUMP || opcode == ECL_OP_LOOP
        || (opcode >= ECL_OP_JUMP_EQUAL_INT
            && opcode <= ECL_OP_JUMP_GREATER_EQUAL_FLOAT);
}

// Returns the word that holds the byte offset of a jump.
static int32_t M_JumpWord(const int16_t opcode)
{
    return opcode <= ECL_OP_LOOP ? 1 : 3;
}

static char **M_TextField(ECL_INSTR *const instr, const int32_t index)
{
    char **const fields[4] = {
        &instr->text,
        &instr->comment,
        &instr->note,
        &instr->note2,
    };
    return fields[index];
}

static void M_FreeTexts(ECL_INSTR *const instr)
{
    for (int32_t i = 0; i < 4; i++) {
        char **const text = M_TextField(instr, i);
        Mem_Free(*text);
        *text = nullptr;
    }
}

static void M_FreeSubs(void)
{
    for (int32_t i = 0; i < m_SubCount; i++) {
        for (int32_t j = 0; j < m_Subs[i].count; j++) {
            M_FreeTexts(&m_Subs[i].instrs[j]);
        }
        Mem_Free(m_Subs[i].instrs);
    }
    Mem_Free(m_Subs);
    m_Subs = nullptr;
    m_SubCount = 0;
}

// Reads the texts of the spell card at start. The name must end within
// its bytes; the other texts end at their size when they do not.
static RESULT M_ReadTexts(
    READER *const reader, const size_t start, ECL_INSTR *const instr)
{
    const uint16_t index = (uint16_t)((uint32_t)instr->args[0].i >> 16);
    FAIL_IF(
        index >= SPELL_CARD_COUNT, "the spell card at 0x%zx is number %u",
        start, index);
    for (int32_t i = 0; i < 4; i++) {
        const M_TEXT *const text = &m_Texts[i];
        char bytes[64];
        Reader_Seek(
            reader, start + M_INSTR_HEADER_SIZE + 4 * (size_t)text->word);
        Reader_ReadBytes(reader, bytes, text->size);
        for (size_t j = 0; j < text->size; j++) {
            bytes[j] = (char)(bytes[j] ^ text->key);
        }
        const char *const end = memchr(bytes, '\0', text->size);
        FAIL_IF(
            end == nullptr && i == 0, "the spell card at 0x%zx has no name",
            start);
        const size_t length =
            end == nullptr ? text->size : (size_t)(end - bytes);
        MUST(
            Cp932_Decode(bytes, length, M_TextField(instr, i)),
            "text %d of the spell card at 0x%zx", i, start);
    }
    return OK;
}

// Reads the instruction at the position into instr, and moves to the next
// one.
static RESULT M_ReadInstr(READER *const reader, ECL_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader), "the instruction at 0x%zx runs past the file",
        start);
    if (instr->time == M_END_TIME) {
        instr->opcode = -1;
        return OK;
    }
    instr->opcode = Reader_ReadI16(reader);
    const int16_t size = Reader_ReadI16(reader);
    Reader_Skip(reader, 1);
    instr->difficulty_mask = Reader_ReadU8(reader);
    instr->param_mask = Reader_ReadU16(reader);
    FAIL_IF(
        Reader_Failed(reader) || size < M_INSTR_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the instruction at 0x%zx runs past the file", start);
    FAIL_IF(
        instr->opcode < 0 || instr->opcode >= ECL_OP_COUNT,
        "the instruction at 0x%zx has opcode %d, which the game does not have",
        start, instr->opcode);
    const int32_t words = (size - M_INSTR_HEADER_SIZE) / 4;
    FAIL_IF(
        words < m_WordsRead[instr->opcode],
        "the instruction at 0x%zx is too short for opcode %d", start,
        instr->opcode);
    for (int32_t i = 0; i < MIN(words, (int32_t)ECL_ARG_COUNT); i++) {
        instr->args[i].i = Reader_ReadI32(reader);
    }
    if (instr->opcode == ECL_OP_START_SPELL_CARD) {
        MUST(M_ReadTexts(reader, start, instr));
    }
    Reader_Seek(reader, start + (size_t)size);
    return OK;
}

// Parses the subroutine at offset up to its end, and turns the byte
// offset of each jump into an instruction index.
static RESULT M_ParseSub(
    READER *const reader, const size_t offset, ECL_SUB *const sub)
{
    FAIL_IF(offset > Reader_Size(reader), "the subroutine is past the file");
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ECL_INSTR instr;
    do {
        memset(&instr, 0, sizeof(instr));
        const RESULT result = M_ReadInstr(reader, &instr);
        M_FreeTexts(&instr);
        MUST(result);
        count++;
    } while (instr.time != M_END_TIME);

    sub->instrs = Mem_AllocArrZ((size_t)count, sizeof(ECL_INSTR));
    sub->count = count;
    int64_t *const offsets = Mem_AllocArr((size_t)count, sizeof(int64_t));
    Reader_Seek(reader, offset);
    RESULT result = OK;
    for (int32_t i = 0; i < count && IS_OK(result); i++) {
        offsets[i] = (int64_t)(Reader_Tell(reader) - offset);
        result = M_ReadInstr(reader, &sub->instrs[i]);
    }
    for (int32_t i = 0; i < count && IS_OK(result); i++) {
        ECL_INSTR *const jump = &sub->instrs[i];
        if (!M_IsJump(jump->opcode)) {
            continue;
        }
        const int64_t target =
            offsets[i] + jump->args[M_JumpWord(jump->opcode)].i;
        jump->target = 0;
        while (jump->target < count && offsets[jump->target] != target) {
            jump->target++;
        }
        if (jump->target == count) {
            result = FAIL(
                "instruction %d jumps to %lld, which is not an instruction", i,
                (long long)target);
        }
    }
    Mem_Free(offsets);
    return result;
}

static bool M_IsConstant(const ECL_INSTR *const instr, const int32_t index)
{
    return (instr->param_mask & (1u << index)) == 0;
}

// Returns whether word index of instr is a constant that names no
// subroutine. A negative constant, which names none, passes.
static bool M_NamesNoSub(const ECL_INSTR *const instr, const int32_t index)
{
    const int32_t value = instr->args[index].i;
    return M_IsConstant(instr, index) && value >= 0 && !EnemyEcl_IsSub(value);
}

// Returns whether word index of instr is a constant outside 0 to count - 1.
static bool M_IsOutside(
    const ECL_INSTR *const instr, const int32_t index, const int32_t count)
{
    const int32_t value = instr->args[index].i;
    return M_IsConstant(instr, index) && (value < 0 || value >= count);
}

static RESULT M_CheckInstr(const ECL_INSTR *const instr)
{
    const int32_t arg0 = instr->args[0].i;
    const int32_t arg1 = instr->args[1].i;
    const int32_t arg2 = instr->args[2].i;
    switch (instr->opcode) {
    case ECL_OP_CALL:
    case ECL_OP_SPAWN_FOLLOWER:
    case ECL_OP_SPAWN_FOLLOWER_RELATIVE:
    case ECL_OP_SPAWN_FOLLOWER_ATTACHED:
    case ECL_OP_SPAWN:
    case ECL_OP_SPAWN_RELATIVE:
        FAIL_IF(!EnemyEcl_IsSub(arg0), "it names subroutine %d", arg0);
        break;
    case ECL_OP_CALL_BOSS:
        FAIL_IF(!EnemyEcl_IsSub(arg1), "it names subroutine %d", arg1);
        break;
    case ECL_OP_SET_INTERRUPT:
        FAIL_IF(M_NamesNoSub(instr, 0), "it names subroutine %d", arg0);
        FAIL_IF(
            M_IsOutside(instr, 1, M_INTERRUPT_COUNT), "it names interrupt %d",
            arg1);
        break;
    case ECL_OP_SET_DEATH_SUB: {
        const int16_t sub = (int16_t)(arg0 & 0xffff);
        FAIL_IF(
            sub >= 0 && !EnemyEcl_IsSub(sub), "it names subroutine %d", sub);
        break;
    }
    case ECL_OP_SET_LIFE_CALLBACK:
        FAIL_IF(
            M_IsOutside(instr, 0, M_LIFE_CALLBACK_COUNT),
            "it names life callback %d", arg0);
        FAIL_IF(M_NamesNoSub(instr, 2), "it names subroutine %d", arg2);
        break;
    case ECL_OP_SET_TIME_CALLBACK:
        FAIL_IF(M_NamesNoSub(instr, 1), "it names subroutine %d", arg1);
        break;
    case ECL_OP_START_THREAD:
        FAIL_IF(
            M_IsOutside(instr, 0, ECL_THREAD_COUNT), "it names thread %d",
            arg0);
        FAIL_IF(M_NamesNoSub(instr, 1), "it names subroutine %d", arg1);
        break;
    case ECL_OP_CALL_FUNC:
        FAIL_IF(
            M_IsOutside(instr, 0, ECL_FUNC_COUNT),
            "it names pattern function %d", arg0);
        break;
    case ECL_OP_SET_FRAME_FUNC:
        // A negative function clears the frame function.
        FAIL_IF(
            M_IsConstant(instr, 0) && arg0 >= ECL_FUNC_COUNT,
            "it names pattern function %d", arg0);
        break;
    case ECL_OP_INTERPOLATE:
        FAIL_IF(
            M_IsOutside(instr, 2, M_CURVE_COUNT), "it names curve %d", arg2);
        break;
    default:
        break;
    }
    return OK;
}

static RESULT M_CheckSubs(void)
{
    for (int32_t i = 0; i < m_SubCount; i++) {
        for (int32_t j = 0; j < m_Subs[i].count; j++) {
            MUST(
                M_CheckInstr(&m_Subs[i].instrs[j]),
                "instruction %d of subroutine %d", j, i);
        }
    }
    return OK;
}

static bool M_IsSpawn(const int16_t opcode)
{
    return (opcode >= ECL_TIMELINE_SPAWN
            && opcode <= ECL_TIMELINE_SPAWN_ANYWHERE_MIRRORED)
        || opcode == ECL_TIMELINE_SPAWN_ITEMS
        || opcode == ECL_TIMELINE_SPAWN_ITEMS_MIRRORED
        || opcode == ECL_TIMELINE_SPAWN_ALWAYS;
}

// Fills the arguments of entry from the words of the file, in the layout
// of its opcode.
static void M_ReadEntryArgs(READER *const args, ECL_TIMELINE_ENTRY *const entry)
{
    if (!M_IsSpawn(entry->opcode)) {
        entry->args.other.arg = Reader_ReadI32(args);
        entry->args.other.interrupt = Reader_ReadI32(args);
        return;
    }
    entry->args.spawn.sub = Reader_ReadI32(args);
    switch (entry->opcode) {
    case ECL_TIMELINE_SPAWN_RANDOM:
    case ECL_TIMELINE_SPAWN_RANDOM_MIRRORED:
        entry->args.spawn.pos.x = Reader_ReadF32(args);
        entry->args.spawn.x_max = Reader_ReadF32(args);
        entry->args.spawn.pos.y = Reader_ReadF32(args);
        break;
    case ECL_TIMELINE_SPAWN_ANYWHERE:
    case ECL_TIMELINE_SPAWN_ANYWHERE_MIRRORED:
        entry->args.spawn.pos.y = Reader_ReadF32(args);
        break;
    default:
        entry->args.spawn.pos.x = Reader_ReadF32(args);
        entry->args.spawn.pos.y = Reader_ReadF32(args);
        break;
    }
    entry->args.spawn.life = Reader_ReadI32(args);
    if (entry->opcode == ECL_TIMELINE_SPAWN_ITEMS
        || entry->opcode == ECL_TIMELINE_SPAWN_ITEMS_MIRRORED) {
        entry->args.spawn.item = -1;
        entry->args.spawn.point_items = Reader_ReadI32(args);
        entry->args.spawn.power_items = Reader_ReadI32(args);
    } else {
        entry->args.spawn.item = Reader_ReadI32(args);
    }
    entry->args.spawn.score = Reader_ReadI32(args);
}

// Reads the timeline entry at the position into entry, and moves to the
// next one. An entry holds only the argument bytes that its size gives it;
// the others are zero. The terminator needs only its time.
static RESULT M_ReadEntry(READER *const reader, ECL_TIMELINE_ENTRY *const entry)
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
        Reader_Failed(reader) || size < M_TIMELINE_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the timeline entry at 0x%zx runs past the file", start);
    uint8_t bytes[4 * M_TIMELINE_ARG_WORDS] = {};
    Reader_ReadBytes(
        reader, bytes,
        MIN((size_t)size - M_TIMELINE_HEADER_SIZE, sizeof(bytes)));
    READER args;
    Reader_OpenBuffer(&args, bytes, sizeof(bytes), nullptr);
    M_ReadEntryArgs(&args, entry);
    FAIL_IF(
        M_IsSpawn(entry->opcode) && !EnemyEcl_IsSub(entry->args.spawn.sub),
        "the timeline entry at 0x%zx spawns subroutine %d", start,
        entry->args.spawn.sub);
    Reader_Seek(reader, start + size);
    return OK;
}

static RESULT M_ParseTimeline(
    READER *const reader, const size_t offset,
    ECL_TIMELINE_ENTRY **const timeline)
{
    FAIL_IF(offset > Reader_Size(reader), "the timeline is past the file");
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ECL_TIMELINE_ENTRY entry;
    do {
        memset(&entry, 0, sizeof(entry));
        MUST(M_ReadEntry(reader, &entry));
        count++;
    } while (entry.time >= 0);
    *timeline = Mem_AllocArrZ((size_t)count, sizeof(ECL_TIMELINE_ENTRY));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadEntry(reader, &(*timeline)[i]));
    }
    return OK;
}

static RESULT M_Parse(READER *const reader)
{
    const int32_t version = Reader_ReadI32(reader);
    const int16_t sub_count = Reader_ReadI16(reader);
    const int16_t timeline_count = Reader_ReadI16(reader);
    int32_t timelines[ECL_TIMELINE_COUNT];
    for (int32_t i = 0; i < ECL_TIMELINE_COUNT; i++) {
        timelines[i] = Reader_ReadI32(reader);
    }
    FAIL_IF(Reader_Failed(reader), "the header runs past the file");
    FAIL_IF(version != M_VERSION, "the file has version 0x%x", version);
    FAIL_IF(
        sub_count < 0 || timeline_count < 0
            || timeline_count > ECL_TIMELINE_COUNT,
        "the header gives %d subroutines and %d timelines", sub_count,
        timeline_count);
    m_Subs = Mem_AllocArrZ((size_t)sub_count, sizeof(ECL_SUB));
    m_SubCount = sub_count;
    for (int32_t i = 0; i < sub_count; i++) {
        Reader_Seek(reader, M_SUB_TABLE + 4 * (size_t)i);
        const int32_t offset = Reader_ReadI32(reader);
        FAIL_IF(
            Reader_Failed(reader) || offset < 0,
            "the subroutine table runs past the file");
        MUST(
            M_ParseSub(reader, (size_t)offset, &m_Subs[i]), "subroutine %d", i);
    }
    MUST(M_CheckSubs());
    m_TimelineCount = timeline_count;
    for (int32_t i = 0; i < timeline_count; i++) {
        FAIL_IF(timelines[i] < 0, "timeline %d is past the file", i);
        MUST(
            M_ParseTimeline(reader, (size_t)timelines[i], &m_Timelines[i]),
            "timeline %d", i);
    }
    return OK;
}

static const char *M_GetPath(void)
{
    const int32_t stage = g_Session->run.stage;
    ASSERT(stage >= 0 && stage < STAGE_COUNT);
    if (!g_Session->run.in_spell_card_practice) {
        return m_Paths[stage];
    }
    const int32_t card = g_Session->run.practice_spell_card;
    if (card >= SPELL_CARD_FIRST_LAST_WORD) {
        ASSERT(card < SPELL_CARD_COUNT);
        return m_LastWordPaths[card - SPELL_CARD_FIRST_LAST_WORD];
    }
    return m_PracticePaths[stage];
}

ECL_INSTR *EnemyEcl_GetInstr(const int16_t sub, const int32_t pc)
{
    ASSERT(EnemyEcl_IsSub(sub));
    const ECL_SUB *const s = &m_Subs[sub];
    ASSERT(pc >= 0 && pc < s->count);
    return &s->instrs[pc];
}

bool EnemyEcl_IsSub(const int32_t sub)
{
    return sub >= 0 && sub < m_SubCount;
}

RESULT EnemyEcl_Load(void)
{
    EnemyEcl_Free();
    const char *const path = M_GetPath();
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = M_Parse(&reader);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        EnemyEcl_Free();
    }
    return Result_Prefix(result, "%s", path);
}

void EnemyEcl_Free(void)
{
    M_FreeSubs();
    for (int32_t i = 0; i < ECL_TIMELINE_COUNT; i++) {
        Mem_Free(m_Timelines[i]);
        m_Timelines[i] = nullptr;
    }
    m_TimelineCount = 0;
}

int32_t EnemyEcl_GetTimelineCount(void)
{
    return m_TimelineCount;
}

const ECL_TIMELINE_ENTRY *EnemyEcl_GetTimeline(const int32_t index)
{
    ASSERT(index >= 0 && index < m_TimelineCount);
    return m_Timelines[index];
}
