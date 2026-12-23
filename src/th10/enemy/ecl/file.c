#include "th10/enemy/ecl/file.h"

#include "th10/anm.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stdio.h>
#include <string.h>

#define M_MAGIC 0x54504353 // SCPT
#define M_VERSION 1
#define M_HEADER_SIZE 0x24
#define M_SUB_HEADER_SIZE 16
#define M_INSTR_HEADER_SIZE 16
#define M_ANIM_MAGIC 0x4D494E41 // ANIM
#define M_ECLI_MAGIC 0x494C4345 // ECLI
#define M_FILE_COUNT 32

// Holds one loaded file as words, which the names and arguments point into.
typedef struct {
    ECL_ARG *words;
    int32_t size;
} M_FILE;

static M_FILE m_Files[M_FILE_COUNT];
static int32_t m_FileCount;
// Holds a subroutine and where its body is.
typedef struct {
    ECL_SUB sub;
    int32_t file;
    int32_t offset;
} M_ENTRY;

// The subroutines, sorted by name.
static M_ENTRY *m_Subs;
static int32_t m_SubCount;
static ECL_INSTR *m_Instrs;
static int32_t m_InstrCount;
static int32_t m_AnmSlots[ECL_ANM_FILE_COUNT];
static int32_t m_AnmCount; // the listed files loaded

// Holds the name word of each opcode plus 1, 0 for none.
static const int8_t m_NameWords[ECL_OP_COUNT] = {
#define M_OP(name, value, handler, name_word) [value] = name_word + 1,
#define M_PENDING_OP(name, value, name_word) [value] = name_word + 1,
    ECL_OPS(M_OP) ECL_PENDING_OPS(M_PENDING_OP)
#undef M_OP
#undef M_PENDING_OP
};

static const bool m_IsOp[ECL_OP_COUNT] = {
#define M_OP(name, value, handler, name_word) [value] = true,
#define M_PENDING_OP(name, value, name_word) [value] = true,
    ECL_OPS(M_OP) ECL_PENDING_OPS(M_PENDING_OP)
#undef M_OP
#undef M_PENDING_OP
};

static const char *M_Text(const M_FILE *const file, const int32_t offset)
{
    return (const char *)file->words + offset;
}

// Returns whether a NUL ends the text at offset before the file does.
static bool M_IsText(const M_FILE *const file, const int32_t offset)
{
    return offset >= 0 && offset < file->size
        && memchr(M_Text(file, offset), 0, (size_t)(file->size - offset))
        != nullptr;
}

static int32_t M_Word(const M_FILE *const file, const int32_t offset)
{
    return file->words[offset / 4].i;
}

// Inserts the subroutines of a file into the table: the first file's in
// its order, a later file's each before the first entry whose name is not
// below its own.
static void M_AddSubs(
    const M_FILE *const file, const int32_t *const offsets,
    const char *const *const names, const int32_t count)
{
    const int32_t kept = m_SubCount;
    m_Subs = Mem_ReallocArr(m_Subs, (size_t)(kept + count), sizeof(M_ENTRY));
    for (int32_t n = 0; n < count; n++) {
        int32_t index = 0;
        if (kept == 0) {
            index = m_SubCount;
        } else {
            while (index < m_SubCount
                   && strcmp(names[n], m_Subs[index].sub.name) > 0) {
                index++;
            }
            memmove(
                &m_Subs[index + 1], &m_Subs[index],
                (size_t)(m_SubCount - index) * sizeof(M_ENTRY));
        }
        m_Subs[index] = (M_ENTRY) {
            .sub = { .name = names[n] },
            .file = (int32_t)(file - m_Files),
            .offset = offsets[n],
        };
        m_SubCount++;
    }
}

static RESULT M_LoadFile(const char *path);

// Loads the ANM files of an ANIM chunk, then the files of the ECLI chunk
// after it. A chunk without ANIM first holds neither.
static RESULT M_LoadChunks(const M_FILE *const file, const int32_t end)
{
    int32_t at = M_HEADER_SIZE;
    if (end - at < 8 || M_Word(file, at) != M_ANIM_MAGIC) {
        return OK;
    }
    const int32_t anm_count = M_Word(file, at + 4);
    FAIL_IF(
        anm_count < 0 || anm_count >= ECL_ANM_FILE_COUNT, "%d ANM files",
        anm_count);
    at += 8;
    for (int32_t i = 0; i < anm_count; i++) {
        FAIL_IF(!M_IsText(file, at) || at >= end, "ANM name %d", i);
        const int32_t slot = ECL_ANM_SLOT_FIRST_LISTED + i;
        MUST(Anm_LoadCached(slot, M_Text(file, at)), "%s", M_Text(file, at));
        m_AnmSlots[i + 1] = slot;
        m_AnmCount = i + 1;
        at += (int32_t)strlen(M_Text(file, at)) + 1;
    }
    at = (at + 3) & ~3;
    if (end - at < 8 || M_Word(file, at) != M_ECLI_MAGIC) {
        return OK;
    }
    const int32_t ecl_count = M_Word(file, at + 4);
    at += 8;
    for (int32_t i = 0; i < ecl_count; i++) {
        FAIL_IF(!M_IsText(file, at) || at >= end, "ECL name %d", i);
        MUST(M_LoadFile(M_Text(file, at)));
        at += (int32_t)strlen(M_Text(file, at)) + 1;
    }
    return OK;
}

static RESULT M_Register(M_FILE *const file)
{
    FAIL_IF(file->size < M_HEADER_SIZE, "no header");
    FAIL_IF(M_Word(file, 0) != M_MAGIC, "not SCPT");
    const int32_t version = M_Word(file, 4) & 0xFFFF;
    FAIL_IF(version != M_VERSION, "version %d", version);
    const int32_t chunk_size = (int32_t)((uint32_t)M_Word(file, 4) >> 16);
    const int32_t sub_count = M_Word(file, 16) & 0xFFFF;
    const int32_t table = M_HEADER_SIZE + chunk_size;
    FAIL_IF(
        table % 4 != 0 || table + sub_count * 4 > file->size,
        "subroutine table at %d", table);
    int32_t *const offsets = Mem_AllocArr((size_t)sub_count, sizeof(int32_t));
    const char **const names = Mem_AllocArr((size_t)sub_count, sizeof(char *));
    int32_t at = table + sub_count * 4;
    RESULT result = OK;
    for (int32_t i = 0; i < sub_count && IS_OK(result); i++) {
        offsets[i] = M_Word(file, table + i * 4);
        names[i] = M_Text(file, at);
        if (!M_IsText(file, at)) {
            result = FAIL("subroutine name %d", i);
        } else if (
            offsets[i] < at || offsets[i] % 4 != 0
            || offsets[i] + M_SUB_HEADER_SIZE > file->size) {
            result = FAIL("subroutine %s at %d", names[i], offsets[i]);
        } else {
            at += (int32_t)strlen(names[i]) + 1;
        }
    }
    if (IS_OK(result)) {
        M_AddSubs(file, offsets, names, sub_count);
    }
    Mem_Free(offsets);
    Mem_Free(names);
    MUST(result);
    return chunk_size != 0 ? M_LoadChunks(file, table) : OK;
}

static RESULT M_LoadFile(const char *const path)
{
    FAIL_IF(
        m_FileCount == M_FILE_COUNT, "%s: more than %d files", path,
        M_FILE_COUNT);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const size_t size = Reader_Size(&reader);
    M_FILE *const file = &m_Files[m_FileCount++];
    file->size = (int32_t)size;
    file->words = Mem_AllocArrZ(size / 4 + 1, sizeof(ECL_ARG));
    Reader_ReadBytes(&reader, file->words, size);
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read, "%s", path);
    return Result_Prefix(M_Register(file), "%s", path);
}

// Returns the end of the subroutine body at start in file: the next body
// of the file, or the file's end.
static int32_t M_BodyEnd(const int32_t file, const int32_t start)
{
    int32_t end = m_Files[file].size;
    for (int32_t i = 0; i < m_SubCount; i++) {
        const int32_t other = m_Subs[i].offset;
        if (m_Subs[i].file == file && other > start && other < end) {
            end = other;
        }
    }
    return end;
}

static void M_AddInstr(const ECL_INSTR *const instr)
{
    m_Instrs =
        Mem_ReallocArr(m_Instrs, (size_t)(m_InstrCount + 1), sizeof(ECL_INSTR));
    m_Instrs[m_InstrCount++] = *instr;
}

static RESULT M_ReadInstr(
    const M_FILE *const file, const int32_t at, const int32_t end,
    ECL_INSTR *const instr)
{
    FAIL_IF(end - at < M_INSTR_HEADER_SIZE, "instruction at %d", at);
    const int32_t word1 = M_Word(file, at + 4);
    const int32_t word2 = M_Word(file, at + 8);
    *instr = (ECL_INSTR) {
        .time = M_Word(file, at),
        .opcode = (int16_t)(word1 & 0xFFFF),
        .size = (uint16_t)((uint32_t)word1 >> 16),
        .param_mask = (uint16_t)(word2 & 0xFFFF),
        .rank_mask = (uint8_t)((uint32_t)word2 >> 16),
        .arg_count = (uint8_t)((uint32_t)word2 >> 24),
        .target = -1,
        .args = &file->words[(at + M_INSTR_HEADER_SIZE) / 4],
    };
    FAIL_IF(
        instr->size < M_INSTR_HEADER_SIZE || instr->size % 4 != 0
            || instr->size > end - at,
        "instruction at %d has size %d", at, instr->size);
    FAIL_IF(
        !EnemyEcl_IsOp(instr->opcode), "opcode %d at %d", instr->opcode, at);
    instr->word_count = (instr->size - M_INSTR_HEADER_SIZE) / 4;
    return OK;
}

// Resolves the name an instruction carries in word name_word. An empty
// name names none.
static RESULT M_ResolveName(ECL_INSTR *const instr, const int32_t name_word)
{
    FAIL_IF(
        name_word >= instr->word_count, "opcode %d has no name", instr->opcode);
    const int32_t length = instr->args[name_word].i;
    const int32_t bytes = (instr->word_count - name_word - 1) * 4;
    const char *const name = (const char *)&instr->args[name_word + 1];
    FAIL_IF(
        length <= 0 || length > bytes
            || memchr(name, 0, (size_t)length) == nullptr,
        "opcode %d has a name of %d bytes", instr->opcode, length);
    if (name[0] == '\0') {
        return OK;
    }
    instr->target = EnemyEcl_FindSub(name);
    FAIL_IF(
        instr->target < 0, "opcode %d names no subroutine %s", instr->opcode,
        name);
    return OK;
}

static RESULT M_ParseSub(M_ENTRY *const entry)
{
    ECL_SUB *const sub = &entry->sub;
    const M_FILE *const file = &m_Files[entry->file];
    const int32_t start = entry->offset + M_SUB_HEADER_SIZE;
    const int32_t end = M_BodyEnd(entry->file, entry->offset);
    sub->first = m_InstrCount;
    sub->count = 0;
    for (int32_t at = start; at < end; sub->count++) {
        ECL_INSTR instr;
        MUST(M_ReadInstr(file, at, end, &instr), "%s", sub->name);
        M_AddInstr(&instr);
        at += instr.size;
    }
    for (int32_t i = 0; i < sub->count; i++) {
        ECL_INSTR *const instr = &m_Instrs[sub->first + i];
        if (instr->opcode == ECL_OP_JUMP || instr->opcode == ECL_OP_JUMP_ZERO
            || instr->opcode == ECL_OP_JUMP_NOT_ZERO) {
            FAIL_IF(instr->word_count < 2, "%s: short jump", sub->name);
            int32_t offset = instr->args[0].i;
            int32_t target = i;
            while (offset > 0 && target < sub->count) {
                offset -= m_Instrs[sub->first + target++].size;
            }
            while (offset < 0 && target > 0) {
                offset += m_Instrs[sub->first + --target].size;
            }
            FAIL_IF(
                offset != 0 || target >= sub->count,
                "%s: jump by %d is not to an instruction", sub->name,
                instr->args[0].i);
            instr->target = sub->first + target;
        }
    }
    return OK;
}

static RESULT M_ResolveNames(void)
{
    for (int32_t i = 0; i < m_InstrCount; i++) {
        ECL_INSTR *const instr = &m_Instrs[i];
        const int32_t name_word = m_NameWords[instr->opcode] - 1;
        if (name_word >= 0) {
            MUST(M_ResolveName(instr, name_word));
        }
    }
    return OK;
}

static RESULT M_Load(const int32_t stage)
{
    char path[16];
    snprintf(path, sizeof(path), "stage%02d.ecl", stage);
    MUST(M_LoadFile(path));
    for (int32_t i = 0; i < m_SubCount; i++) {
        MUST(M_ParseSub(&m_Subs[i]));
    }
    return M_ResolveNames();
}

RESULT EnemyEcl_Load(const int32_t stage)
{
    EnemyEcl_Free();
    m_AnmSlots[0] = ECL_ANM_SLOT_BULLET;
    const RESULT result = M_Load(stage);
    if (!IS_OK(result)) {
        EnemyEcl_Free();
    }
    return result;
}

void EnemyEcl_Free(void)
{
    for (int32_t i = 1; i <= m_AnmCount; i++) {
        Anm_Free(m_AnmSlots[i]);
    }
    m_AnmCount = 0;
    for (int32_t i = 0; i < m_FileCount; i++) {
        Mem_Free(m_Files[i].words);
    }
    Mem_Free(m_Subs);
    Mem_Free(m_Instrs);
    memset(m_Files, 0, sizeof(m_Files));
    m_FileCount = 0;
    m_Subs = nullptr;
    m_SubCount = 0;
    m_Instrs = nullptr;
    m_InstrCount = 0;
    for (int32_t i = 0; i < ECL_ANM_FILE_COUNT; i++) {
        m_AnmSlots[i] = -1;
    }
}

int32_t EnemyEcl_FindSub(const char *const name)
{
    int32_t low = 0;
    int32_t high = m_SubCount - 1;
    while (low <= high) {
        const int32_t middle = low + (high - low) / 2;
        const int32_t order = strcmp(name, m_Subs[middle].sub.name);
        if (order == 0) {
            return middle;
        }
        if (order < 0) {
            high = middle - 1;
        } else {
            low = middle + 1;
        }
    }
    return -1;
}

const ECL_SUB *EnemyEcl_GetSub(const int32_t sub)
{
    return &m_Subs[sub].sub;
}

int32_t EnemyEcl_GetSubCount(void)
{
    return m_SubCount;
}

ECL_INSTR *EnemyEcl_GetInstr(const int32_t index)
{
    return &m_Instrs[index];
}

int32_t EnemyEcl_GetAnmSlot(const int32_t file)
{
    return file >= 0 && file < ECL_ANM_FILE_COUNT ? m_AnmSlots[file] : -1;
}

bool EnemyEcl_IsOp(const int32_t opcode)
{
    return opcode >= 0 && opcode < ECL_OP_COUNT && m_IsOp[opcode];
}
