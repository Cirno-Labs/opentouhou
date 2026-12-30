#include "th11/enemy/ecl/file.h"

#include "th11/anm.h"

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
#define M_ANM_FILE_COUNT (ANM_FILE_COUNT - ECL_ANM_SLOT_FIRST_LISTED + 1)

typedef struct {
    uint8_t *bytes;
    int32_t size;
} M_FILE;

static M_FILE m_Files[M_FILE_COUNT];
static int32_t m_FileCount;
typedef struct {
    ECL_SUB sub;
    int32_t file;
    int32_t offset;
} M_ENTRY;

static M_ENTRY *m_Subs;
static int32_t m_SubCount;
static ECL_INSTR *m_Instrs;
static int32_t m_InstrCount;
static int32_t m_AnmSlots[M_ANM_FILE_COUNT];
static int32_t m_AnmCount; // the listed files loaded

static int32_t M_NameWord(const int32_t opcode)
{
    switch (opcode) {
    case ECL_OP_CALL:
    case ECL_OP_SPAWN_CHILD:
    case ECL_OP_SPAWN_CHILD_ID:
    case ECL_OP_SPAWN:
    case ECL_OP_SPAWN_ABS:
    case ECL_OP_SPAWN_MIRRORED:
    case ECL_OP_SPAWN_ABS_MIRRORED:
    case ECL_OP_SPAWN_NO_BOSS:
    case ECL_OP_SPAWN_ABS_NO_BOSS:
    case ECL_OP_SPAWN_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_3D:
    case ECL_OP_SPAWN_3D_NO_BOSS:
        return 0;
    case ECL_OP_SET_INTERRUPT:
        return 3;
    case ECL_OP_SET_TIME_CALLBACK:
        return 1;
    default:
        return -1;
    }
}

static const char *M_Text(const M_FILE *const file, const int32_t offset)
{
    return (const char *)file->bytes + offset;
}

static bool M_IsText(
    const M_FILE *const file, const int32_t offset, const int32_t end)
{
    return offset >= 0 && offset < end && end <= file->size
        && memchr(M_Text(file, offset), 0, (size_t)(end - offset)) != nullptr;
}

static int32_t M_Word(const M_FILE *const file, const int32_t offset)
{
    READER reader;
    Reader_OpenBuffer(&reader, file->bytes, (size_t)file->size, nullptr);
    Reader_Seek(&reader, (size_t)offset);
    const int32_t value = Reader_ReadI32(&reader);
    Reader_Close(&reader);
    return value;
}

static void M_AddSubs(
    const M_FILE *const file, const int32_t *const offsets,
    const char *const *const names, const int32_t count)
{
    const int32_t kept = m_SubCount;
    m_Subs = Mem_ReallocArr(m_Subs, (size_t)(kept + count), sizeof(M_ENTRY));
    for (int32_t n = 0; n < count; n++) {
        int32_t index = 0;
        if (file == &m_Files[0]) {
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

static RESULT M_LoadChunks(const M_FILE *const file, const int32_t end)
{
    int32_t at = M_HEADER_SIZE;
    if (end - at < 4 || M_Word(file, at) != M_ANIM_MAGIC) {
        return OK;
    }
    FAIL_IF(end - at < 8, "truncated ANIM header");
    const int32_t anm_count = M_Word(file, at + 4);
    FAIL_IF(
        anm_count < 0 || anm_count >= M_ANM_FILE_COUNT, "%d ANM files",
        anm_count);
    at += 8;
    for (int32_t i = 0; i < anm_count; i++) {
        FAIL_IF(!M_IsText(file, at, end), "ANM name %d", i);
        const int32_t slot = ECL_ANM_SLOT_FIRST_LISTED + i;
        MUST(Anm_LoadCached(slot, M_Text(file, at)), "%s", M_Text(file, at));
        m_AnmSlots[i + 1] = slot;
        if (m_AnmCount < i + 1) {
            m_AnmCount = i + 1;
        }
        at += (int32_t)strlen(M_Text(file, at)) + 1;
    }
    at = (at + 3) & ~3;
    if (end - at < 4 || M_Word(file, at) != M_ECLI_MAGIC) {
        return OK;
    }
    FAIL_IF(end - at < 8, "truncated ECLI header");
    const int32_t ecl_count = M_Word(file, at + 4);
    FAIL_IF(
        ecl_count < 0 || ecl_count > M_FILE_COUNT, "bad include count %d",
        ecl_count);
    at += 8;
    for (int32_t i = 0; i < ecl_count; i++) {
        FAIL_IF(!M_IsText(file, at, end), "ECL name %d", i);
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
        table % 4 != 0 || table > file->size
            || sub_count > (file->size - table) / 4,
        "subroutine table at %d", table);
    int32_t *const offsets = Mem_AllocArr((size_t)sub_count, sizeof(int32_t));
    const char **const names = Mem_AllocArr((size_t)sub_count, sizeof(char *));
    int32_t at = table + sub_count * 4;
    RESULT result = OK;
    for (int32_t i = 0; i < sub_count && IS_OK(result); i++) {
        offsets[i] = M_Word(file, table + i * 4);
        if (!M_IsText(file, at, file->size)) {
            result = FAIL("subroutine name %d", i);
        } else {
            names[i] = M_Text(file, at);
        }
        if (IS_OK(result)
            && (offsets[i] < at || offsets[i] % 4 != 0
                || offsets[i] > file->size - M_SUB_HEADER_SIZE)) {
            result = FAIL("subroutine %s at %d", names[i], offsets[i]);
        } else if (IS_OK(result)) {
            at += (int32_t)strlen(names[i]) + 1;
        }
    }
    for (int32_t i = 0; i < sub_count && IS_OK(result); i++) {
        if (offsets[i] < at) {
            result = FAIL("subroutine %s overlaps the names", names[i]);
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
    if (size > INT32_MAX - 3) {
        Reader_Close(&reader);
        return FAIL("%s: ECL file is too large", path);
    }
    M_FILE *const file = &m_Files[m_FileCount++];
    file->size = (int32_t)size;
    file->bytes = Mem_Alloc(size + 1);
    Reader_ReadBytes(&reader, file->bytes, size);
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read, "%s", path);
    return Result_Prefix(M_Register(file), "%s", path);
}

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
    READER reader;
    Reader_OpenBuffer(&reader, file->bytes + at, M_INSTR_HEADER_SIZE, nullptr);
    memset(instr, 0, sizeof(*instr));
    instr->time = Reader_ReadI32(&reader);
    instr->opcode = Reader_ReadI16(&reader);
    instr->size = Reader_ReadU16(&reader);
    instr->param_mask = Reader_ReadU16(&reader);
    instr->rank_mask = Reader_ReadU8(&reader);
    instr->arg_count = Reader_ReadU8(&reader);
    Reader_Close(&reader);
    instr->target = -1;
    FAIL_IF(
        instr->size < M_INSTR_HEADER_SIZE || instr->size % 4 != 0
            || instr->size > end - at,
        "instruction at %d has size %d", at, instr->size);
    // The original dispatch passes other opcodes to its host. The loader
    // retains their words; recognizing an instruction is the runner's job.
    instr->word_count = (instr->size - M_INSTR_HEADER_SIZE) / 4;
    instr->payload = file->bytes + at + M_INSTR_HEADER_SIZE;
    if (instr->word_count > 0) {
        instr->args = Mem_AllocArr((size_t)instr->word_count, sizeof(ECL_ARG));
        Reader_OpenBuffer(
            &reader, instr->payload, (size_t)instr->word_count * 4, nullptr);
        for (int32_t i = 0; i < instr->word_count; i++) {
            instr->args[i].i = Reader_ReadI32(&reader);
        }
        Reader_Close(&reader);
    }
    return OK;
}

static RESULT M_ResolveName(ECL_INSTR *const instr, const int32_t name_word)
{
    FAIL_IF(
        name_word >= instr->word_count, "opcode %d has no name", instr->opcode);
    const int32_t length = instr->args[name_word].i;
    const int32_t bytes = (instr->word_count - name_word - 1) * 4;
    const char *const name =
        (const char *)instr->payload + (size_t)(name_word + 1) * 4;
    FAIL_IF(
        length <= 0 || length > bytes
            || memchr(name, 0, (size_t)length) == nullptr,
        "opcode %d has a name of %d bytes", instr->opcode, length);
    if (name[0] == '\0') {
        return OK;
    }
    instr->target = EnemyEcl_FindSub(name);
    // Included libraries can name a subroutine supplied by their caller.
    // The original looks it up when executing, not while installing a file.
    return OK;
}

static RESULT M_ParseSub(M_ENTRY *const entry)
{
    ECL_SUB *const sub = &entry->sub;
    const M_FILE *const file = &m_Files[entry->file];
    const int32_t start = entry->offset + M_SUB_HEADER_SIZE;
    const int32_t end = M_BodyEnd(entry->file, entry->offset);
    FAIL_IF(start > end, "%s: overlapping subroutine headers", sub->name);
    sub->first = m_InstrCount;
    sub->count = 0;
    for (int32_t at = start; at < end; sub->count++) {
        ECL_INSTR instr;
        MUST(M_ReadInstr(file, at, end, &instr), "%s", sub->name);
        M_AddInstr(&instr);
        at += instr.size;
    }
    // A VM that runs off the sub waits here for good, as the original does
    // on the next sub's header, whose first word as a time is never due.
    M_AddInstr(&(ECL_INSTR) { .time = INT32_MAX, .target = -1 });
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
        const int32_t name_word = M_NameWord(instr->opcode);
        if (name_word >= 0) {
            MUST(M_ResolveName(instr, name_word));
        }
    }
    return OK;
}

static RESULT M_Load(const char *const path)
{
    MUST(M_LoadFile(path));
    for (int32_t i = 0; i < m_SubCount; i++) {
        MUST(M_ParseSub(&m_Subs[i]));
    }
    return M_ResolveNames();
}

RESULT EnemyEcl_Load(const int32_t stage)
{
    char path[32];
    snprintf(path, sizeof(path), "stage%02d.ecl", stage);
    return EnemyEcl_LoadFile(path);
}

RESULT EnemyEcl_LoadFile(const char *const path)
{
    EnemyEcl_Free();
    m_AnmSlots[0] = ECL_ANM_SLOT_BULLET;
    const RESULT result = M_Load(path);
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
        Mem_Free(m_Files[i].bytes);
    }
    Mem_Free(m_Subs);
    for (int32_t i = 0; i < m_InstrCount; i++) {
        Mem_Free(m_Instrs[i].args);
    }
    Mem_Free(m_Instrs);
    memset(m_Files, 0, sizeof(m_Files));
    m_FileCount = 0;
    m_Subs = nullptr;
    m_SubCount = 0;
    m_Instrs = nullptr;
    m_InstrCount = 0;
    for (int32_t i = 0; i < M_ANM_FILE_COUNT; i++) {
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
    return m_FileCount > 0 && file >= 0 && file < M_ANM_FILE_COUNT
        ? m_AnmSlots[file]
        : -1;
}
