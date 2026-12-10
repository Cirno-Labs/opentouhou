#include "th05/assets/loaders/scripts.h"

#include "core/base/cp932.h"

#include <string.h>

static RESULT M_ParseStage(
    READER *const reader, STAGE_SCRIPT *const stage, size_t titles[3],
    STAGE_WAVE *const waves, STAGE_SPAWN *const spawns)
{
    Reader_Skip(reader, 2);
    for (size_t i = 0; i < 3; i++) {
        titles[i] = Reader_Tell(reader);
        while (Reader_ReadU8(reader) != 0) {}
        MUST(Reader_Result(reader));
    }
    stage->order_count = Reader_ReadU8(reader);
    stage->order = Reader_Borrow(reader, stage->order_count);
    stage->speed_count = Reader_ReadU8(reader);
    stage->speeds = Reader_Borrow(reader, stage->speed_count);
    MUST(Reader_Result(reader));
    FAIL_IF(
        stage->order_count < 5 || stage->speed_count <= stage->order_count
            || stage->speeds[stage->order_count] != 0,
        "Invalid STD map order or speeds");
    stage->script_count = Reader_ReadU8(reader);
    FAIL_IF(
        stage->script_count == 0 || stage->script_count > 32,
        "Invalid STD script count");
    for (size_t i = 0; i < stage->script_count; i++) {
        ENEMY_SCRIPT *const script = &stage->scripts[i];
        script->size = Reader_ReadU8(reader);
        script->offset = (uint16_t)(Reader_Tell(reader) - 2);
        script->bytes = Reader_Borrow(reader, script->size);
        MUST(Reader_Result(reader));
        FAIL_IF(script->size == 0, "Empty STD enemy script");
    }
    Reader_Skip(reader, 1);
    stage->wave_count = 0;
    stage->spawn_count = 0;
    while (true) {
        const uint16_t offset = (uint16_t)(Reader_Tell(reader) - 2);
        const uint16_t frame = Reader_ReadU16(reader);
        MUST(Reader_Result(reader));
        if (frame == 0) {
            stage->terminator = offset;
            return OK;
        }
        const uint8_t count = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        FAIL_IF(
            count == 0 || (size_t)count * 8 > Reader_Remaining(reader),
            "Invalid STD spawn extent");
        if (waves != nullptr) {
            waves[stage->wave_count] = (STAGE_WAVE) {
                .frame = frame,
                .offset = offset,
                .first_spawn = stage->spawn_count,
                .spawn_count = count,
            };
        }
        stage->wave_count++;
        for (size_t i = 0; i < count; i++) {
            STAGE_SPAWN spawn = {
                .offset = (uint16_t)(Reader_Tell(reader) - 2),
            };
            spawn.script = Reader_ReadU8(reader);
            spawn.x = Reader_ReadI16(reader);
            spawn.y = Reader_ReadI16(reader);
            spawn.item = Reader_ReadU8(reader);
            spawn.subtype = Reader_ReadU8(reader);
            Reader_Skip(reader, 1);
            FAIL_IF(
                spawn.script >= stage->script_count,
                "STD spawn references missing script");
            if (spawns != nullptr) {
                spawns[stage->spawn_count] = spawn;
            }
            stage->spawn_count++;
        }
    }
}

// Decodes the three CP932 titles at starts into one block from allocator.
static RESULT M_DecodeTitles(
    const uint8_t *const bytes, const size_t starts[3],
    const ALLOCATOR *const allocator, STAGE_SCRIPT *const stage)
{
    char *titles[3] = {};
    size_t size = 0;
    RESULT result = OK;
    for (size_t i = 0; i < 3 && IS_OK(result); i++) {
        const char *const title = (const char *)bytes + starts[i];
        result = Cp932_Decode(title, strlen(title), &titles[i]);
        size += IS_OK(result) ? strlen(titles[i]) + 1 : 0;
    }
    if (IS_OK(result)) {
        char *const block = Allocator_Alloc(allocator, size);
        const char **const fields[3] = {
            &stage->stage_title,
            &stage->stage_song_title,
            &stage->boss_song_title,
        };
        size_t at = 0;
        for (size_t i = 0; i < 3; i++) {
            const size_t length = strlen(titles[i]) + 1;
            memcpy(block + at, titles[i], length);
            *fields[i] = block + at;
            at += length;
        }
    }
    for (size_t i = 0; i < 3; i++) {
        Mem_Free(titles[i]);
    }
    return result;
}

RESULT Scripts_LoadStage(
    READER *const reader, const ALLOCATOR *const allocator,
    STAGE_SCRIPT *const out)
{
    memset(out, 0, sizeof(*out));
    const size_t start = Reader_Tell(reader);
    const size_t size = (size_t)Reader_ReadU16(reader) + 2;
    MUST(Reader_Result(reader));
    FAIL_IF(
        size < 5 || size - 2 > Reader_Remaining(reader), "Invalid STD extent");
    Reader_Seek(reader, start);
    uint8_t *const scratch = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(scratch);
        return result;
    }
    READER view = {};
    Reader_OpenBuffer(&view, scratch, size, nullptr);
    STAGE_SCRIPT stage = {};
    size_t titles[3] = {};
    result = M_ParseStage(&view, &stage, titles, nullptr, nullptr);
    Reader_Close(&view);
    if (IS_OK(result)) {
        result = M_DecodeTitles(scratch, titles, allocator, &stage);
    }
    if (!IS_OK(result)) {
        Mem_Free(scratch);
        return result;
    }
    uint8_t *const storage = Allocator_Alloc(allocator, size);
    memcpy(storage, scratch, size);
    Mem_Free(scratch);
    STAGE_WAVE *const waves = stage.wave_count == 0
        ? nullptr
        : Allocator_Alloc(allocator, stage.wave_count * sizeof(*waves));
    STAGE_SPAWN *const spawns = stage.spawn_count == 0
        ? nullptr
        : Allocator_Alloc(allocator, stage.spawn_count * sizeof(*spawns));
    Reader_OpenBuffer(&view, storage, size, nullptr);
    result = M_ParseStage(&view, &stage, titles, waves, spawns);
    Reader_Close(&view);
    stage.storage = storage;
    stage.storage_size = size;
    stage.waves = waves;
    stage.spawns = spawns;
    MUST(result);
    *out = stage;
    return OK;
}

static RESULT M_ParseMap(
    READER *const reader, MAP_SECTION *const sections, uint8_t *const required)
{
    for (size_t section = 0; section < Reader_Size(reader) / 320; section++) {
        for (size_t row = 0; row < 5; row++) {
            for (size_t column = 0; column < 24; column++) {
                const uint16_t address = Reader_ReadU16(reader);
                FAIL_IF(address < 72, "Invalid MAP tile address");
                const uint32_t relative = address - 72;
                FAIL_IF(
                    relative % 2 != 0 || relative % 1280 > 6
                        || relative / 1280 >= 25,
                    "Invalid MAP tile address");
                const uint8_t tile =
                    (uint8_t)((relative % 1280) / 2 * 25 + relative / 1280);
                if (tile >= *required) {
                    *required = tile + 1;
                }
                sections[section].tiles[row][column] = tile;
            }
            Reader_Skip(reader, 16);
        }
    }
    return Reader_Result(reader);
}

RESULT Scripts_LoadMap(
    READER *const reader, const ALLOCATOR *const allocator,
    STAGE_MAP *const out)
{
    memset(out, 0, sizeof(*out));
    const uint16_t size = Reader_ReadU16(reader);
    Reader_Skip(reader, 6);
    MUST(Reader_Result(reader));
    FAIL_IF(
        size == 0 || size % 320 != 0 || size / 320 > 32
            || size > Reader_Remaining(reader),
        "Invalid MAP section extent");
    READER view = Reader_Slice(reader, size);
    MAP_SECTION sections[32] = {};
    STAGE_MAP map = { .count = size / 320 };
    MUST(M_ParseMap(&view, sections, &map.required_tile_count));
    MAP_SECTION *const storage =
        Allocator_Alloc(allocator, map.count * sizeof(*storage));
    memcpy(storage, sections, map.count * sizeof(*storage));
    map.sections = storage;
    *out = map;
    return OK;
}

RESULT Scripts_ValidateStage(
    const STAGE_SCRIPT *const stage, const STAGE_MAP *const map)
{
    FAIL_IF(
        stage->storage == nullptr || map->sections == nullptr,
        "Stage resources are not loaded");
    for (size_t i = 0; i < stage->order_count; i++) {
        FAIL_IF(
            stage->order[i] % 2 != 0 || stage->order[i] / 2 >= map->count,
            "STD order references missing MAP section");
    }
    return OK;
}

RESULT Scripts_LoadDemo(
    READER *const reader, const ALLOCATOR *const allocator,
    DEMO_DATA *const out)
{
    memset(out, 0, sizeof(*out));
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(
        size != 2 * 5000 && size != 2 * 20000,
        "Demo requires two banks of 5000 or 20000 frames");
    uint8_t *const bytes = Reader_ReadAlloc(reader, size, allocator);
    MUST(Reader_Result(reader));
    out->actions = bytes;
    out->focus = bytes + size / 2;
    out->frame_count = (uint16_t)(size / 2);
    return OK;
}

RESULT Scripts_LoadText(
    READER *const reader, const ALLOCATOR *const allocator,
    SCRIPT_TEXT *const out)
{
    memset(out, 0, sizeof(*out));
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size > 65535, "Text script exceeds 65535 bytes");
    char *const bytes = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    char *text = nullptr;
    result = Cp932_Decode(bytes, size, &text);
    Mem_Free(bytes);
    MUST(result);
    const size_t length = strlen(text);
    char *const storage = Allocator_Alloc(allocator, length + 1);
    memcpy(storage, text, length + 1);
    Mem_Free(text);
    out->text = storage;
    out->size = length;
    return OK;
}

void Scripts_FreeText(SCRIPT_TEXT *const text, const ALLOCATOR *const allocator)
{
    if (text->text != nullptr) {
        Allocator_Free(allocator, (void *)text->text, text->size + 1);
    }
    memset(text, 0, sizeof(*text));
}

// The kinds of the commands with one byte parameter, by opcode.
static const DIALOGUE_COMMAND_KIND m_DialogueKinds[13] = {
    [0x02] = DIALOGUE_FACE,
    [0x09] = DIALOGUE_WHITE_OUT,
    [0x0a] = DIALOGUE_WHITE_IN,
    [0x0c] = DIALOGUE_GAIJI,
};

// Decodes one command at *at, or nothing for an ignored byte; box tells
// whether a text box is open.
static RESULT M_DialogueCommand(
    const uint8_t *const bytes, const size_t end, size_t *const at,
    bool *const box, SCRIPT_COMMAND *const out, bool *const decoded)
{
    *decoded = true;
    memset(out, 0, sizeof(*out));
    const uint8_t c = bytes[(*at)++];
    if (c == 0xff) {
        out->kind = *box ? DIALOGUE_KEY : DIALOGUE_STOP;
        *box = false;
        return OK;
    }
    if (*box && c != 0x0b && c != 0x0c && c != 0x0d && c <= 0x0e) {
        return FAIL("TX2 command 0x%02x inside a box", c);
    }
    switch (c) {
    case 0x00:
    case 0x01:
        out->kind = c == 0 ? DIALOGUE_SIDE_PLAYER : DIALOGUE_SIDE_BOSS;
        return OK;
    case 0x02:
    case 0x09:
    case 0x0a:
    case 0x0c:
        FAIL_IF(*at >= end, "TX2 command without its parameter");
        out->kind = m_DialogueKinds[c];
        out->value = bytes[(*at)++];
        return OK;
    case 0x03:
    case 0x05: {
        size_t length = 0;
        while (*at + length < end && bytes[*at + length] != 0) {
            length++;
        }
        FAIL_IF(
            *at + length >= end || length == 0 || length >= sizeof(out->name),
            "Invalid TX2 file name");
        memcpy(out->name, bytes + *at, length);
        *at += length + 1;
        out->kind = c == 0x03 ? DIALOGUE_LOAD_PATTERNS : DIALOGUE_MUSIC;
        return OK;
    }
    case 0x04:
        out->kind = DIALOGUE_CLEAR_PATTERNS;
        return OK;
    case 0x06:
        FAIL_IF(end - *at < 5, "TX2 sprite without its parameters");
        out->kind = DIALOGUE_SPRITE;
        out->left = (int16_t)(bytes[*at] | bytes[*at + 1] << 8);
        out->top = (int16_t)(bytes[*at + 2] | bytes[*at + 3] << 8);
        out->value = bytes[*at + 4];
        *at += 5;
        return OK;
    case 0x0b:
        out->kind = DIALOGUE_LINE;
        return OK;
    case 0x0d:
        // Inside a box, the original only goes on with the box.
        out->kind = DIALOGUE_BOX;
        *decoded = !*box;
        *box = true;
        return OK;
    case 0x0e:
        out->kind = DIALOGUE_WIPE;
        return OK;
    default:
        break;
    }
    if (!*box) {
        *decoded = false;
        return OK;
    }
    FAIL_IF(*at >= end, "TX2 character without its second byte");
    out->kind = DIALOGUE_TEXT;
    out->text[0] = c;
    out->text[1] = bytes[(*at)++];
    return OK;
}

// Decodes bytes[first, end) into out, or only counts with out nullptr.
static RESULT M_DialogueCommands(
    const uint8_t *const bytes, const size_t first, const size_t end,
    SCRIPT_COMMAND *const out, int32_t *const count)
{
    *count = 0;
    bool box = false;
    size_t at = first;
    while (at < end) {
        SCRIPT_COMMAND command;
        bool decoded = false;
        MUST(M_DialogueCommand(bytes, end, &at, &box, &command, &decoded));
        if (decoded) {
            if (out != nullptr) {
                out[*count] = command;
            }
            (*count)++;
        }
    }
    FAIL_IF(box, "TX2 script ends inside a box");
    return OK;
}

RESULT Scripts_LoadDialogue(
    const uint8_t *const bytes, const size_t size, const uint8_t character,
    const ALLOCATOR *const allocator, SCRIPT_COMMAND **const commands,
    int32_t *const count)
{
    *commands = nullptr;
    *count = 0;
    FAIL_IF(character >= 4 || size < 10, "Invalid TX2 header or character");
    const size_t first = bytes[character * 2] | bytes[character * 2 + 1] << 8;
    const size_t end = bytes[character * 2 + 2] | bytes[character * 2 + 3] << 8;
    FAIL_IF(
        first < 10 || first > end || end > size, "Invalid TX2 script range");
    int32_t total = 0;
    MUST(M_DialogueCommands(bytes, first, end, nullptr, &total));
    SCRIPT_COMMAND *const out =
        Allocator_AllocZ(allocator, (size_t)(total + 1) * sizeof(*out));
    MUST(M_DialogueCommands(bytes, first, end, out, count));
    *commands = out;
    return OK;
}
