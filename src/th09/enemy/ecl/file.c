#include "th09/enemy/ecl/file.h"

#include "th09/player.h"
#include "th09/session.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_VERSION 0x900
#define M_HEADER_SIZE 8
#define M_INSTR_HEADER_SIZE 12
#define M_END_TIME -1
#define M_ENEMY_PATH "enemy.ecl"
#define M_INTERRUPT_COUNT 0x20
#define M_LIFE_CALLBACK_COUNT 4

// Holds the subroutines of one file.
typedef struct {
    ECL_SUB *subs;
    int32_t count;
} M_FILE;

// Holds the number of argument words that each opcode reads.
static const uint8_t m_WordsRead[ECL_OP_COUNT] = {
    [2] = 1,   [4] = 2,    [5] = 3,    [6] = 2,   [7] = 2,   [8] = 2,
    [9] = 2,   [10] = 2,   [11] = 2,   [12] = 2,  [13] = 2,  [14] = 2,
    [15] = 2,  [16] = 2,   [17] = 2,   [18] = 2,  [19] = 2,  [20] = 3,
    [21] = 3,  [22] = 3,   [23] = 3,   [24] = 3,  [25] = 3,  [26] = 3,
    [27] = 3,  [28] = 3,   [29] = 3,   [30] = 1,  [31] = 1,  [32] = 2,
    [33] = 2,  [34] = 5,   [35] = 4,   [36] = 8,  [37] = 1,  [38] = 4,
    [39] = 5,  [40] = 4,   [41] = 4,   [42] = 4,  [43] = 4,  [44] = 4,
    [45] = 4,  [46] = 4,   [47] = 4,   [48] = 4,  [49] = 4,  [50] = 4,
    [51] = 4,  [52] = 1,   [54] = 1,   [55] = 1,  [56] = 6,  [57] = 2,
    [58] = 1,  [59] = 1,   [60] = 6,   [61] = 2,  [63] = 2,  [64] = 4,
    [65] = 2,  [66] = 4,   [67] = 3,   [68] = 2,  [69] = 4,  [70] = 1,
    [71] = 1,  [72] = 7,   [73] = 4,   [74] = 3,  [75] = 4,  [77] = 2,
    [78] = 2,  [79] = 1,   [80] = 1,   [81] = 1,  [82] = 1,  [86] = 3,
    [87] = 3,  [88] = 2,   [89] = 2,   [93] = 7,  [94] = 7,  [96] = 8,
    [97] = 8,  [98] = 8,   [99] = 8,   [100] = 8, [101] = 8, [102] = 8,
    [103] = 8, [104] = 8,  [105] = 1,  [106] = 1, [110] = 2, [111] = 7,
    [113] = 2, [114] = 13, [115] = 13, [116] = 1, [117] = 2, [118] = 2,
    [119] = 4, [120] = 1,  [121] = 1,  [124] = 1, [125] = 1, [126] = 2,
    [127] = 1, [128] = 5,  [129] = 1,  [130] = 1, [131] = 1, [132] = 1,
    [133] = 3, [134] = 2,  [135] = 2,  [136] = 2, [137] = 2, [138] = 1,
    [139] = 3, [140] = 6,  [143] = 1,  [144] = 2, [145] = 1, [146] = 1,
    [147] = 1, [149] = 1,  [150] = 2,  [151] = 1, [152] = 6, [155] = 1,
    [156] = 1, [157] = 4,  [159] = 1,  [160] = 1, [161] = 1, [163] = 1,
    [165] = 1, [166] = 4,  [167] = 2,  [169] = 1, [170] = 2, [171] = 2,
    [172] = 3, [173] = 1,  [175] = 1,  [177] = 1, [178] = 3, [182] = 1,
    [183] = 1, [185] = 1,  [187] = 1,
};

// Marks the opcodes of ECL_OPS.
static const bool m_IsOp[ECL_OP_COUNT] = {
#define M_ENTRY(name, value, handler) [value] = true,
    ECL_OPS(M_ENTRY)
#undef M_ENTRY
};

static M_FILE m_Files[SIDE_COUNT][ECL_FILE_COUNT];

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

static void M_FreeFile(M_FILE *const file)
{
    for (int32_t i = 0; i < file->count; i++) {
        Mem_Free(file->subs[i].instrs);
    }
    Mem_Free(file->subs);
    file->subs = nullptr;
    file->count = 0;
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
        instr->opcode < 0 || instr->opcode >= ECL_OP_COUNT
            || !m_IsOp[instr->opcode],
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
// subroutine of file. A negative constant, which names none, passes.
static bool M_NamesNoSub(
    const SIDE_ID side, const ECL_FILE file, const ECL_INSTR *const instr,
    const int32_t index)
{
    const int32_t value = instr->args[index].i;
    return M_IsConstant(instr, index) && value >= 0
        && !EnemyEcl_IsSub(side, file, value);
}

// Returns whether word index of instr is a constant outside 0 to count - 1.
static bool M_IsOutside(
    const ECL_INSTR *const instr, const int32_t index, const int32_t count)
{
    const int32_t value = instr->args[index].i;
    return M_IsConstant(instr, index) && (value < 0 || value >= count);
}

// Checks what instr of file names. Threads, interrupts and the death
// subroutine start in enemy.ecl and the spawns in the character's file,
// whichever file names them.
static RESULT M_CheckInstr(
    const SIDE_ID side, const ECL_FILE file, const ECL_INSTR *const instr)
{
    const int32_t arg0 = instr->args[0].i;
    const int32_t arg1 = instr->args[1].i;
    const int32_t arg2 = instr->args[2].i;
    switch (instr->opcode) {
    case ECL_OP_CALL:
        FAIL_IF(
            !EnemyEcl_IsSub(side, file, arg0), "it names subroutine %d", arg0);
        break;
    case ECL_OP_SPAWN:
    case ECL_OP_SPAWN_RELATIVE:
        FAIL_IF(
            !EnemyEcl_IsSub(side, ECL_FILE_CHARACTER, arg0),
            "it spawns subroutine %d", arg0);
        break;
    case ECL_OP_SET_INTERRUPT:
        FAIL_IF(
            M_NamesNoSub(side, ECL_FILE_ENEMY, instr, 0),
            "it names subroutine %d", arg0);
        FAIL_IF(
            M_IsOutside(instr, 1, M_INTERRUPT_COUNT), "it names interrupt %d",
            arg1);
        break;
    case ECL_OP_SET_DEATH_SUB: {
        const int16_t sub = (int16_t)(arg0 & 0xffff);
        FAIL_IF(
            sub >= 0 && !EnemyEcl_IsSub(side, ECL_FILE_ENEMY, sub),
            "it names subroutine %d", sub);
        break;
    }
    case ECL_OP_SET_LIFE_CALLBACK:
        FAIL_IF(
            M_IsOutside(instr, 0, M_LIFE_CALLBACK_COUNT),
            "it names life callback %d", arg0);
        break;
    case ECL_OP_START_THREAD:
        FAIL_IF(
            M_IsOutside(instr, 0, ECL_THREAD_COUNT), "it names thread %d",
            arg0);
        FAIL_IF(
            M_NamesNoSub(side, ECL_FILE_ENEMY, instr, 1),
            "it names subroutine %d", arg1);
        break;
    case ECL_OP_CALL_FUNC:
        FAIL_IF(
            M_IsOutside(instr, 0, ECL_FUNC_COUNT), "it names function %d",
            arg0);
        break;
    case ECL_OP_SET_FRAME_FUNC:
        // A negative function clears the frame function.
        FAIL_IF(
            M_IsConstant(instr, 0) && arg0 >= ECL_FUNC_COUNT,
            "it names function %d", arg0);
        break;
    case ECL_OP_INTERPOLATE:
        FAIL_IF(
            M_IsOutside(instr, 2, ECL_INTERP_COUNT), "it names curve %d", arg2);
        break;
    default:
        break;
    }
    return OK;
}

static RESULT M_Parse(READER *const reader, M_FILE *const file)
{
    const int32_t version = Reader_ReadI32(reader);
    const int16_t sub_count = Reader_ReadI16(reader);
    const int16_t timeline_count = Reader_ReadI16(reader);
    FAIL_IF(Reader_Failed(reader), "the header runs past the file");
    FAIL_IF(version != M_VERSION, "the file has version 0x%x", version);
    FAIL_IF(
        sub_count < 0 || timeline_count < 0,
        "the header gives %d subroutines and %d timelines", sub_count,
        timeline_count);
    file->subs = Mem_AllocArrZ((size_t)sub_count, sizeof(ECL_SUB));
    file->count = sub_count;
    const size_t table = M_HEADER_SIZE + 4 * (size_t)timeline_count;
    for (int32_t i = 0; i < sub_count; i++) {
        Reader_Seek(reader, table + 4 * (size_t)i);
        const int32_t offset = Reader_ReadI32(reader);
        FAIL_IF(
            Reader_Failed(reader) || offset < 0,
            "the subroutine table runs past the file");
        MUST(
            M_ParseSub(reader, (size_t)offset, &file->subs[i]), "subroutine %d",
            i);
    }
    return OK;
}

static RESULT M_LoadFile(
    const SIDE_ID side, const ECL_FILE index, const char *const path)
{
    M_FILE *const file = &m_Files[side][index];
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = M_Parse(&reader, file);
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", path);
}

static RESULT M_CheckFile(const SIDE_ID side, const ECL_FILE index)
{
    const M_FILE *const file = &m_Files[side][index];
    for (int32_t i = 0; i < file->count; i++) {
        for (int32_t j = 0; j < file->subs[i].count; j++) {
            MUST(
                M_CheckInstr(side, index, &file->subs[i].instrs[j]),
                "instruction %d of subroutine %d", j, i);
        }
    }
    return OK;
}

RESULT EnemyEcl_Load(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    EnemyEcl_Free(side);
    const SIDE_ID other = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    const int32_t character = g_Session->run.characters[other];
    RESULT result = M_LoadFile(side, ECL_FILE_ENEMY, M_ENEMY_PATH);
    if (IS_OK(result)) {
        const char *const path = g_PlayerCharacters[character]->ecl_path;
        result = M_LoadFile(side, ECL_FILE_CHARACTER, path);
    }
    for (ECL_FILE i = 0; i < ECL_FILE_COUNT && IS_OK(result); i++) {
        result = M_CheckFile(side, i);
    }
    if (!IS_OK(result)) {
        EnemyEcl_Free(side);
    }
    return result;
}

void EnemyEcl_Free(const SIDE_ID side)
{
    for (ECL_FILE i = 0; i < ECL_FILE_COUNT; i++) {
        M_FreeFile(&m_Files[side][i]);
    }
}

ECL_INSTR *EnemyEcl_GetInstr(
    const SIDE_ID side, const ECL_FILE file, const int16_t sub,
    const int32_t pc)
{
    ASSERT(EnemyEcl_IsSub(side, file, sub));
    const ECL_SUB *const s = &m_Files[side][file].subs[sub];
    ASSERT(pc >= 0 && pc < s->count);
    return &s->instrs[pc];
}

bool EnemyEcl_IsSub(const SIDE_ID side, const ECL_FILE file, const int32_t sub)
{
    return sub >= 0 && sub < m_Files[side][file].count;
}
