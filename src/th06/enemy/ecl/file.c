#include "th06/enemy/ecl/file.h"

#include "th06/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "shell/game.h"

#include <string.h>

#define M_HEADER_SIZE 0x10
#define M_INSTR_HEADER_SIZE 12
#define M_END_TIME -1
#define M_TIMELINE_HEADER_SIZE 8
#define M_TIMELINE_ARGS_SIZE 20
#define M_SPELL_NAME_OFFSET 4

static const char *const m_Paths[8] = {
    "dummy",
    "data/ecldata1.ecl",
    "data/ecldata2.ecl",
    "data/ecldata3.ecl",
    "data/ecldata4.ecl",
    "data/ecldata5.ecl",
    "data/ecldata6.ecl",
    "data/ecldata7.ecl",
};

static ECL_SUB *m_Subs;
static int32_t m_SubCount;
static ECL_TIMELINE_ENTRY *m_Timeline;

static void M_FreeSubs(void)
{
    for (int32_t i = 0; i < m_SubCount; i++) {
        for (int32_t j = 0; j < m_Subs[i].count; j++) {
            Mem_Free(m_Subs[i].instrs[j].text);
        }
        Mem_Free(m_Subs[i].instrs);
    }
    Mem_Free(m_Subs);
    m_Subs = nullptr;
    m_SubCount = 0;
}

static RESULT M_ReadText(
    READER *const reader, const size_t size, ECL_INSTR *const instr)
{
    char *const bytes = Mem_Alloc(size);
    Reader_ReadBytes(reader, bytes, size);
    const char *const end = memchr(bytes, '\0', size);
    RESULT result = OK;
    if (end == nullptr) {
        result = FAIL("the spell card name runs past its instruction");
    } else {
        result = Cp932_Decode(bytes, (size_t)(end - bytes), &instr->text);
    }
    Mem_Free(bytes);
    return result;
}

static bool M_IsOpcode(const int16_t opcode)
{
    switch (opcode) {
#define M_CASE(name, value, handler) case ECL_OP_##name:
        ECL_OPS(M_CASE)
#undef M_CASE
        return true;
    default:
        return false;
    }
}

// Reads the instruction at the position into instr, and moves to the
// next one.
static RESULT M_ReadInstr(READER *const reader, ECL_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadI32(reader);
    if (instr->time == M_END_TIME) {
        instr->opcode = -1;
        return OK;
    }
    instr->opcode = Reader_ReadI16(reader);
    const int16_t size = Reader_ReadI16(reader);
    Reader_Skip(reader, 1);
    instr->difficulty_mask = Reader_ReadU8(reader);
    Reader_Skip(reader, 2);
    FAIL_IF(
        Reader_Failed(reader) || size < M_INSTR_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the instruction at 0x%zx runs past the file", start);
    FAIL_IF(
        !M_IsOpcode(instr->opcode),
        "the instruction at 0x%zx has opcode %d, which the game does not have",
        start, instr->opcode);
    const int32_t words =
        MIN((size - M_INSTR_HEADER_SIZE) / 4, (int32_t)ECL_ARG_COUNT);
    for (int32_t i = 0; i < words; i++) {
        instr->args[i] = Reader_ReadI32(reader);
    }
    if (instr->opcode == ECL_OP_START_SPELL_CARD) {
        const size_t offset = M_INSTR_HEADER_SIZE + M_SPELL_NAME_OFFSET;
        FAIL_IF(
            (size_t)size <= offset, "the spell card at 0x%zx has no name",
            start);
        Reader_Seek(reader, start + offset);
        MUST(M_ReadText(reader, (size_t)size - offset, instr));
    }
    Reader_Seek(reader, start + (size_t)size);
    return OK;
}

static bool M_IsJump(const int16_t opcode)
{
    return opcode == ECL_OP_JUMP || opcode == ECL_OP_LOOP
        || (opcode >= ECL_OP_JUMP_LESS && opcode <= ECL_OP_JUMP_NOT_EQUAL);
}

// Parses the subroutine at offset up to its end, and turns the byte
// offset of each jump into an instruction index.
static RESULT M_ParseSub(
    READER *const reader, const size_t offset, ECL_SUB *const sub)
{
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ECL_INSTR instr;
    do {
        instr = (ECL_INSTR) {};
        const RESULT result = M_ReadInstr(reader, &instr);
        Mem_Free(instr.text);
        MUST(result);
        FAIL_IF(
            Reader_Failed(reader), "instruction %d runs past the file", count);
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
        const int64_t target = offsets[i] + jump->args[1];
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

// Returns whether value, a subroutine that may be negative for none,
// names a subroutine of the file.
static bool M_IsSubOrNone(const int32_t value)
{
    return value < 0 || EnemyEcl_IsSub((int16_t)value);
}

static RESULT M_CheckSubs(void)
{
    for (int32_t i = 0; i < m_SubCount; i++) {
        for (int32_t j = 0; j < m_Subs[i].count; j++) {
            const ECL_INSTR *const instr = &m_Subs[i].instrs[j];
            bool valid = true;
            switch (instr->opcode) {
            case ECL_OP_CALL:
            case ECL_OP_CALL_LESS:
            case ECL_OP_CALL_LESS_EQUAL:
            case ECL_OP_CALL_EQUAL:
            case ECL_OP_CALL_GREATER:
            case ECL_OP_CALL_GREATER_EQUAL:
            case ECL_OP_CALL_NOT_EQUAL:
            case ECL_OP_SPAWN:
                valid = EnemyEcl_IsSub((int16_t)instr->args[0]);
                break;
            case ECL_OP_SET_DEATH_SUB:
            case ECL_OP_SET_INTERRUPT:
            case ECL_OP_SET_LIFE_CALLBACK_SUB:
            case ECL_OP_SET_TIME_CALLBACK_SUB:
                valid = M_IsSubOrNone(instr->args[0]);
                break;
            default:
                break;
            }
            FAIL_IF(
                !valid, "instruction %d of subroutine %d names subroutine %d",
                j, i, instr->args[0]);
        }
    }
    return OK;
}

// Reads the timeline entry at the position into entry, and moves to the
// next one. An entry holds only the argument bytes that its size gives it;
// the others are zero.
static RESULT M_ReadTimelineEntry(
    READER *const reader, ECL_TIMELINE_ENTRY *const entry)
{
    const size_t start = Reader_Tell(reader);
    entry->time = Reader_ReadI16(reader);
    FAIL_IF(Reader_Failed(reader), "the timeline runs past the file");
    if (entry->time < 0) {
        return OK;
    }
    entry->arg = Reader_ReadI16(reader);
    entry->opcode = Reader_ReadI16(reader);
    const int16_t size = Reader_ReadI16(reader);
    FAIL_IF(
        Reader_Failed(reader) || size < M_TIMELINE_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the timeline entry at 0x%zx runs past the file", start);
    uint8_t bytes[M_TIMELINE_ARGS_SIZE] = {};
    Reader_ReadBytes(
        reader, bytes,
        MIN((size_t)size - M_TIMELINE_HEADER_SIZE, sizeof(bytes)));
    READER args;
    Reader_OpenBuffer(&args, bytes, sizeof(bytes), nullptr);
    entry->args.spawn.pos.x = Reader_ReadF32(&args);
    entry->args.spawn.pos.y = Reader_ReadF32(&args);
    entry->args.spawn.pos.z = Reader_ReadF32(&args);
    entry->args.spawn.life = Reader_ReadI16(&args);
    entry->args.spawn.item = Reader_ReadI16(&args);
    entry->args.spawn.score = Reader_ReadI32(&args);
    if (entry->opcode == ECL_TIMELINE_INTERRUPT_BOSS) {
        Reader_Seek(&args, 0);
        entry->args.interrupt.boss = Reader_ReadI32(&args);
        entry->args.interrupt.interrupt = Reader_ReadI32(&args);
    }
    FAIL_IF(
        entry->opcode >= ECL_TIMELINE_SPAWN
            && entry->opcode <= ECL_TIMELINE_SPAWN_RANDOM_MIRRORED_DEFAULT
            && !EnemyEcl_IsSub(entry->arg),
        "the timeline entry at 0x%zx spawns subroutine %d", start, entry->arg);
    Reader_Seek(reader, start + (size_t)size);
    return OK;
}

static RESULT M_ParseTimeline(READER *const reader, const size_t offset)
{
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ECL_TIMELINE_ENTRY entry;
    do {
        entry = (ECL_TIMELINE_ENTRY) {};
        MUST(M_ReadTimelineEntry(reader, &entry));
        count++;
    } while (entry.time >= 0);
    m_Timeline = Mem_AllocArrZ((size_t)count, sizeof(ECL_TIMELINE_ENTRY));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadTimelineEntry(reader, &m_Timeline[i]));
    }
    return OK;
}

static RESULT M_Parse(READER *const reader)
{
    const int16_t sub_count = Reader_ReadI16(reader);
    Reader_Skip(reader, 2);
    const int32_t timeline = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader) || sub_count < 0 || timeline < 0, "bad header");
    m_Subs = Mem_AllocArrZ((size_t)sub_count, sizeof(ECL_SUB));
    m_SubCount = sub_count;
    for (int32_t i = 0; i < sub_count; i++) {
        Reader_Seek(reader, M_HEADER_SIZE + 4 * (size_t)i);
        const int32_t offset = Reader_ReadI32(reader);
        FAIL_IF(
            Reader_Failed(reader) || offset < 0,
            "the subroutine table runs past the file");
        MUST(
            M_ParseSub(reader, (size_t)offset, &m_Subs[i]), "subroutine %d", i);
    }
    MUST(M_CheckSubs());
    return M_ParseTimeline(reader, (size_t)timeline);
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
    const int32_t stage = g_Session->run.stage;
    ASSERT(stage >= 0 && stage < (int32_t)ARRAY_SIZE(m_Paths));
    const char *const path = m_Paths[stage];
    READER reader;
    MUST(Vfs_Open(Shell_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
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
    Mem_Free(m_Timeline);
    m_Timeline = nullptr;
}

const ECL_TIMELINE_ENTRY *EnemyEcl_GetTimeline(void)
{
    ASSERT(m_Timeline != nullptr);
    return m_Timeline;
}
