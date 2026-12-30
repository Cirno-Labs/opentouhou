#include "th11/anm/file.h"

#include "th11/anm/lists.h"
#include "th11/anm/texture.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_HEADER_SIZE 0x40
#define M_INSTR_HEADER_SIZE 8
#define M_VERSION 7

typedef enum {
    M_OP_END = -1,
    M_OP_JUMP = 4,
    M_OP_LOOP = 5,
    M_OP_JUMP_EQ_INT = 28,
    M_OP_JUMP_GE_FLOAT = 39,
} M_OP;

static ANM_FILE m_Files[ANM_FILE_COUNT];

static int32_t M_JumpArg(const int16_t opcode)
{
    if (opcode == M_OP_JUMP) {
        return 0;
    }
    if (opcode == M_OP_LOOP) {
        return 1;
    }
    if (opcode >= M_OP_JUMP_EQ_INT && opcode <= M_OP_JUMP_GE_FLOAT) {
        return 2;
    }
    return -1;
}

static size_t M_ReadInstr(READER *const reader, ANM_INSTR *const instr)
{
    memset(instr, 0, sizeof(*instr));
    Reader_Read(reader, &instr->opcode);
    const uint16_t size = Reader_ReadU16(reader);
    Reader_Read(reader, &instr->time);
    Reader_Read(reader, &instr->param_mask);
    if (instr->opcode == M_OP_END) {
        return Reader_Failed(reader) ? 0 : M_INSTR_HEADER_SIZE;
    }
    if (size < M_INSTR_HEADER_SIZE || size % 4 != 0
        || (size - M_INSTR_HEADER_SIZE) / 4 > ANM_INSTR_ARG_COUNT) {
        return 0;
    }
    const int32_t jump_arg = M_JumpArg(instr->opcode);
    if (jump_arg >= 0 && size < M_INSTR_HEADER_SIZE + (jump_arg + 2) * 4) {
        return 0;
    }
    for (int32_t i = 0; i < (size - M_INSTR_HEADER_SIZE) / 4; i++) {
        Reader_Read(reader, &instr->args[i].i);
    }
    return Reader_Failed(reader) ? 0 : size;
}

static RESULT M_ParseScript(
    READER *const reader, const size_t offset, ANM_SCRIPT *const script)
{
    Reader_Seek(reader, offset);
    int32_t count = 0;
    ANM_INSTR instr;
    do {
        FAIL_IF(
            M_ReadInstr(reader, &instr) == 0,
            "instruction %d of the script at %zu is malformed", count, offset);
        count++;
    } while (instr.opcode != M_OP_END);

    ANM_INSTR *const instrs = Mem_AllocArr((size_t)count, sizeof(ANM_INSTR));
    uint32_t *const offsets = Mem_AllocArr((size_t)count, sizeof(uint32_t));
    Reader_Seek(reader, offset);
    uint32_t position = 0;
    for (int32_t i = 0; i < count; i++) {
        offsets[i] = position;
        position += (uint32_t)M_ReadInstr(reader, &instrs[i]);
    }
    script->instrs = instrs;
    script->count = count;

    RESULT result = OK;
    for (int32_t i = 0; i < count && IS_OK(result); i++) {
        const int32_t arg = M_JumpArg(instrs[i].opcode);
        if (arg < 0) {
            continue;
        }
        const uint32_t jump = (uint32_t)instrs[i].args[arg].i;
        int32_t target = 0;
        while (target < count && offsets[target] != jump) {
            target++;
        }
        if (target == count) {
            result = FAIL("jump to %u is not an instruction", jump);
        }
        instrs[i].args[arg].i = target;
    }
    Mem_Free(offsets);
    return result;
}

static RESULT M_Parse(
    READER *const reader, ANM_FILE *const file, const int32_t n,
    int32_t *const sprites, int32_t *const scripts)
{
    const uint32_t version = Reader_ReadU32(reader);
    const int32_t sprite_count = Reader_ReadU16(reader);
    const int32_t script_count = Reader_ReadU16(reader);
    Reader_Skip(reader, 2);
    const int32_t width = Reader_ReadU16(reader);
    const int32_t height = Reader_ReadU16(reader);
    FAIL_IF(
        Reader_Failed(reader) || Reader_Size(reader) < M_HEADER_SIZE
            || width <= 0 || height <= 0,
        "bad header");
    FAIL_IF(version != M_VERSION, "version %u is not %d", version, M_VERSION);
    FAIL_IF(
        4 * (uint64_t)sprite_count + 8 * (uint64_t)script_count
            > Reader_Size(reader) - M_HEADER_SIZE,
        "the sprite and script tables run past the file");
    const size_t table_end =
        M_HEADER_SIZE + 4 * (size_t)sprite_count + 8 * (size_t)script_count;
    const int32_t texture_slot = ANM_SLOT_TEXTURE(file->slot, n);
    MUST(Anm_ReadTexture(reader, texture_slot));
    file->texture_count = n + 1;
    GFX_TEXTURE *const texture = Anm_GetTexture(texture_slot);
    const float texture_width = (float)GfxTexture_GetWidth(texture);
    const float texture_height = (float)GfxTexture_GetHeight(texture);
    const float scale_x = texture_width / (float)width;
    const float scale_y = texture_height / (float)height;

    for (int32_t i = 0; i < sprite_count; i++) {
        Reader_Seek(reader, M_HEADER_SIZE + 4 * (size_t)i);
        const size_t offset = Reader_ReadU32(reader);
        FAIL_IF(
            offset < table_end || offset > Reader_Size(reader)
                || Reader_Size(reader) - offset < 20,
            "sprite %d is outside the ANM", i);
        Reader_Seek(reader, offset + 4);
        const float x = Reader_ReadF32(reader);
        const float y = Reader_ReadF32(reader);
        const float w = Reader_ReadF32(reader);
        const float h = Reader_ReadF32(reader);
        FAIL_IF(Reader_Failed(reader), "bad sprite %d", i);
        ANM_SPRITE *const sprite = &file->sprites[(*sprites)++];
        sprite->texture = texture_slot;
        sprite->x0 = scale_x * x;
        sprite->y0 = scale_y * y;
        sprite->x1 = (x + w) * scale_x;
        sprite->y1 = (y + h) * scale_y;
        sprite->texture_width = texture_width;
        sprite->texture_height = texture_height;
        sprite->scale_x = scale_x;
        sprite->scale_y = scale_y;
        sprite->u0 = sprite->x0 / sprite->texture_width;
        sprite->u1 = sprite->x1 / sprite->texture_width;
        sprite->v0 = sprite->y0 / sprite->texture_height;
        sprite->v1 = sprite->y1 / sprite->texture_height;
        sprite->width = (sprite->x1 - sprite->x0) / scale_x;
        sprite->height = (sprite->y1 - sprite->y0) / scale_y;
    }

    for (int32_t i = 0; i < script_count; i++) {
        Reader_Seek(
            reader,
            M_HEADER_SIZE + 4 * (size_t)sprite_count + 8 * (size_t)i + 4);
        const size_t offset = Reader_ReadU32(reader);
        FAIL_IF(
            Reader_Failed(reader) || offset < table_end
                || offset > Reader_Size(reader)
                || Reader_Size(reader) - offset < M_INSTR_HEADER_SIZE,
            "bad script %d", i);
        MUST(
            M_ParseScript(reader, offset, &file->scripts[(*scripts)++]),
            "script %d", i);
    }
    return OK;
}

static RESULT M_Next(
    READER *const file, const size_t base, size_t *const next,
    int32_t *const sprites, int32_t *const scripts)
{
    FAIL_IF(
        base > Reader_Size(file) || Reader_Size(file) - base < M_HEADER_SIZE,
        "truncated ANM header");
    Reader_Seek(file, base);
    const uint32_t version = Reader_ReadU32(file);
    const int32_t sprite_count = Reader_ReadU16(file);
    const int32_t script_count = Reader_ReadU16(file);
    Reader_Seek(file, base + 36);
    const uint32_t offset = Reader_ReadU32(file);
    MUST(Reader_Result(file));
    FAIL_IF(version != M_VERSION, "version %u is not %d", version, M_VERSION);
    const uint64_t table_size =
        M_HEADER_SIZE + 4 * (uint64_t)sprite_count + 8 * (uint64_t)script_count;
    FAIL_IF(
        table_size > Reader_Size(file) - base,
        "the sprite and script tables run past the file");
    FAIL_IF(
        offset != 0
            && (offset < table_size
                || offset > Reader_Size(file) - base - M_HEADER_SIZE),
        "the next ANM is outside the file");
    FAIL_IF(
        *sprites > INT32_MAX - sprite_count
            || *scripts > INT32_MAX - script_count,
        "too many ANM sprites or scripts");
    *sprites += sprite_count;
    *scripts += script_count;
    *next = offset == 0 ? 0 : base + (size_t)offset;
    return OK;
}

static RESULT M_LoadChain(READER *const reader, ANM_FILE *const file)
{
    file->loaded = true;
    int32_t last = 0;
    int32_t sprite_count = 0;
    int32_t script_count = 0;
    for (size_t base = 0;; last++) {
        FAIL_IF(last >= INT32_MAX / ANM_FILE_COUNT, "too many ANM textures");
        size_t next = 0;
        MUST(M_Next(reader, base, &next, &sprite_count, &script_count));
        if (next == 0) {
            break;
        }
        base = next;
    }
    file->sprites = Mem_AllocArrZ((size_t)sprite_count, sizeof(ANM_SPRITE));
    file->scripts = Mem_AllocArrZ((size_t)script_count, sizeof(ANM_SCRIPT));
    file->sprite_count = sprite_count;
    file->script_count = script_count;
    int32_t sprites = 0;
    int32_t scripts = 0;
    size_t base = 0;
    for (int32_t n = 0; n <= last; n++) {
        size_t next = 0;
        int32_t unused_sprites = 0;
        int32_t unused_scripts = 0;
        MUST(M_Next(reader, base, &next, &unused_sprites, &unused_scripts));
        Reader_Seek(reader, base);
        const size_t size = next == 0 ? Reader_Remaining(reader) : next - base;
        READER anm = Reader_Slice(reader, size);
        const RESULT result = M_Parse(&anm, file, n, &sprites, &scripts);
        Reader_Close(&anm);
        MUST(result, "ANM %d", n);
        base = next;
    }
    return OK;
}

RESULT Anm_Load(const int32_t slot, const char *const path)
{
    ASSERT(slot >= 0 && slot < ANM_FILE_COUNT);
    Anm_Free(slot);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    ANM_FILE *const file = &m_Files[slot];
    file->slot = slot;
    const RESULT result = M_LoadChain(&reader, file);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Anm_Free(slot);
    }
    return Result_Prefix(result, "%s", path);
}

RESULT Anm_LoadCached(const int32_t slot, const char *const path)
{
    if (Anm_GetFile(slot) != nullptr) {
        return OK;
    }
    return Anm_Load(slot, path);
}

void Anm_Free(const int32_t slot)
{
    if (slot < 0 || slot >= ANM_FILE_COUNT || !m_Files[slot].loaded) {
        return;
    }
    ANM_FILE *const file = &m_Files[slot];
    Hook_Call(ANM_EVENT_FILE_FREE, (void *)&slot);
    Anm_RemoveFile(slot);
    for (int32_t i = 0; i < file->script_count; i++) {
        Mem_Free(file->scripts[i].instrs);
    }
    for (int32_t i = 0; i < file->texture_count; i++) {
        Anm_FreeTexture(ANM_SLOT_TEXTURE(slot, i));
    }
    Mem_Free(file->sprites);
    Mem_Free(file->scripts);
    memset(file, 0, sizeof(*file));
}

const ANM_FILE *Anm_GetFile(const int32_t slot)
{
    if (slot < 0 || slot >= ANM_FILE_COUNT || !m_Files[slot].loaded) {
        return nullptr;
    }
    return &m_Files[slot];
}
