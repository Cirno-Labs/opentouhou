#include "th095/enemy/ecl/file.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_VERSION 0x800
#define M_HEADER_SIZE 8
#define M_TIMELINE_TABLE_SIZE (4 * ECL_TIMELINE_COUNT)
#define M_INSTR_HEADER_SIZE 12
#define M_TIMELINE_HEADER_SIZE 8
#define M_END_TIME -1

static ECL_SUB *m_Subs;
static int32_t m_SubCount;
static ECL_TIMELINE m_Timelines[ECL_TIMELINE_COUNT];
static int32_t m_TimelineCount;

static bool M_IsJump(const int16_t opcode)
{
    return opcode == ECL_OP_JUMP || opcode == ECL_OP_LOOP
        || (opcode >= ECL_OP_JUMP_EQUAL_INT
            && opcode <= ECL_OP_JUMP_GREATER_EQUAL_FLOAT);
}

// Returns the word that holds a jump's byte offset; the word before it
// holds the time that the jump sets.
static int32_t M_JumpWord(const int16_t opcode)
{
    return opcode <= ECL_OP_LOOP ? 1 : 3;
}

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
    Reader_Skip(reader, 2);
    instr->param_mask = Reader_ReadU16(reader);
    FAIL_IF(
        Reader_Failed(reader) || size < M_INSTR_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the instruction at 0x%zx runs past the file", start);
    const int32_t words = (size - M_INSTR_HEADER_SIZE) / 4;
    for (int32_t i = 0; i < MIN(words, (int32_t)ECL_ARG_COUNT); i++) {
        instr->args[i].i = Reader_ReadI32(reader);
    }
    FAIL_IF(
        M_IsJump(instr->opcode) && words <= M_JumpWord(instr->opcode),
        "the jump at 0x%zx has no target", start);
    Reader_Seek(reader, start + (size_t)size);
    return OK;
}

static RESULT M_ResolveJumps(ECL_SUB *const sub, const int64_t *const offsets)
{
    for (int32_t i = 0; i < sub->count; i++) {
        ECL_INSTR *const jump = &sub->instrs[i];
        if (!M_IsJump(jump->opcode)) {
            continue;
        }
        const int64_t target =
            offsets[i] + jump->args[M_JumpWord(jump->opcode)].i;
        jump->target = 0;
        while (jump->target < sub->count && offsets[jump->target] != target) {
            jump->target++;
        }
        FAIL_IF(
            jump->target == sub->count,
            "instruction %d jumps to %lld, which is not an instruction", i,
            (long long)target);
    }
    return OK;
}

static RESULT M_ParseSub(
    READER *const reader, const size_t offset, ECL_SUB *const sub)
{
    FAIL_IF(offset > Reader_Size(reader), "the subroutine is past the file");
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ECL_INSTR instr;
    do {
        memset(&instr, 0, sizeof(instr));
        MUST(M_ReadInstr(reader, &instr));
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
    if (IS_OK(result)) {
        result = M_ResolveJumps(sub, offsets);
    }
    Mem_Free(offsets);
    return result;
}

static RESULT M_ReadTimelineInstr(
    READER *const reader, ECL_TIMELINE_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader), "the instruction at 0x%zx runs past the file",
        start);
    if (instr->time < 0) {
        return OK;
    }
    instr->opcode = Reader_ReadI16(reader);
    const uint8_t size = Reader_ReadU8(reader);
    Reader_Skip(reader, 1);
    FAIL_IF(
        Reader_Failed(reader) || size < M_TIMELINE_HEADER_SIZE
            || (size_t)size > Reader_Size(reader) - start,
        "the instruction at 0x%zx runs past the file", start);
    const int32_t words = (size - M_TIMELINE_HEADER_SIZE) / 4;
    for (int32_t i = 0; i < MIN(words, (int32_t)ECL_TIMELINE_ARG_COUNT); i++) {
        instr->args[i].i = Reader_ReadI32(reader);
    }
    Reader_Seek(reader, start + size);
    return OK;
}

static RESULT M_ParseTimeline(
    READER *const reader, const size_t offset, ECL_TIMELINE *const timeline)
{
    FAIL_IF(offset > Reader_Size(reader), "the timeline is past the file");
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ECL_TIMELINE_INSTR instr;
    do {
        memset(&instr, 0, sizeof(instr));
        MUST(M_ReadTimelineInstr(reader, &instr));
        count++;
    } while (instr.time >= 0);
    timeline->instrs = Mem_AllocArrZ((size_t)count, sizeof(*timeline->instrs));
    timeline->count = count;
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadTimelineInstr(reader, &timeline->instrs[i]));
    }
    return OK;
}

static RESULT M_ReadOffset(READER *const reader, const size_t at, size_t *out)
{
    Reader_Seek(reader, at);
    const int32_t offset = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader) || offset < 0, "the table runs past the file");
    *out = (size_t)offset;
    return OK;
}

static RESULT M_Parse(READER *const reader)
{
    const int32_t version = Reader_ReadI32(reader);
    const int16_t sub_count = Reader_ReadI16(reader);
    const int16_t timeline_count = Reader_ReadI16(reader);
    FAIL_IF(Reader_Failed(reader), "the header runs past the file");
    FAIL_IF(version != M_VERSION, "the file has version 0x%x", version);
    FAIL_IF(
        sub_count < 0 || timeline_count < 0
            || timeline_count > ECL_TIMELINE_COUNT,
        "the header gives %d subroutines and %d timelines", sub_count,
        timeline_count);
    m_Subs = Mem_AllocArrZ((size_t)sub_count, sizeof(ECL_SUB));
    m_SubCount = sub_count;
    m_TimelineCount = timeline_count;
    size_t offset = 0;
    for (int32_t i = 0; i < timeline_count; i++) {
        MUST(M_ReadOffset(reader, M_HEADER_SIZE + 4 * (size_t)i, &offset));
        MUST(
            M_ParseTimeline(reader, offset, &m_Timelines[i]), "timeline %d", i);
    }
    const size_t table = M_HEADER_SIZE + M_TIMELINE_TABLE_SIZE;
    for (int32_t i = 0; i < sub_count; i++) {
        MUST(M_ReadOffset(reader, table + 4 * (size_t)i, &offset));
        MUST(M_ParseSub(reader, offset, &m_Subs[i]), "subroutine %d", i);
    }
    return OK;
}

RESULT EnemyEcl_Load(const char *const path)
{
    EnemyEcl_Free();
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
    for (int32_t i = 0; i < m_SubCount; i++) {
        Mem_Free(m_Subs[i].instrs);
    }
    Mem_Free(m_Subs);
    m_Subs = nullptr;
    m_SubCount = 0;
    for (int32_t i = 0; i < ECL_TIMELINE_COUNT; i++) {
        Mem_Free(m_Timelines[i].instrs);
    }
    memset(m_Timelines, 0, sizeof(m_Timelines));
    m_TimelineCount = 0;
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

int32_t EnemyEcl_GetTimelineCount(void)
{
    return m_TimelineCount;
}

const ECL_TIMELINE *EnemyEcl_GetTimeline(const int32_t index)
{
    ASSERT(index >= 0 && index < m_TimelineCount);
    return &m_Timelines[index];
}
