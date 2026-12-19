#include "th09/replay.h"

#include "th09/buttons.h"
#include "th09/gui.h"
#include "th09/saves.h"
#include "th09/session.h"
#include "th09/settings.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define M_PLAIN_SIZE 0xc0
#define M_FILL_OFFSET 0x14
#define M_KEY_OFFSET 0x15
#define M_CIPHER_START 0x18
#define M_HEADER_SIZE 0x1ec
#define M_STREAM_HEADER_SIZE 0x20
#define M_FRAME_SIZE 2
#define M_VERSION 2
#define M_CHECKSUM_START 0x3f000318u
#define M_NAME_SIZE 9
#define M_DIFFICULTY_COUNT 5
#define M_CHARACTER_COUNT 16
// The original has no limit; this one keeps a damaged size from
// allocating without end.
#define M_MAX_DATA_SIZE 0x1000000
#define M_PLAY_PRIORITY 6
#define M_SKIP_PRIORITY 0x1b
// Playback runs dialogue at three calcs a frame.
#define M_SKIP_PERIOD 3
#define M_STREAM_REGION_COUNT (SIDE_COUNT * REPLAY_ROUND_COUNT)
#define M_REGION_COUNT (M_STREAM_REGION_COUNT + REPLAY_ROUND_COUNT)

typedef struct {
    uint32_t size; // the file up to the user section
    uint32_t compressed_size;
    uint32_t data_size;
    uint32_t image_size; // the plain header and the data
    uint32_t streams[SIDE_COUNT][REPLAY_ROUND_COUNT];
    uint32_t fps[REPLAY_ROUND_COUNT];
} M_LAYOUT;

static uint32_t M_U32(const uint8_t *const bytes, const size_t offset)
{
    return (uint32_t)bytes[offset] | (uint32_t)bytes[offset + 1] << 8
        | (uint32_t)bytes[offset + 2] << 16 | (uint32_t)bytes[offset + 3] << 24;
}

static RESULT M_Decrypt(uint8_t *const bytes, const size_t size)
{
    FAIL_IF(memcmp(bytes, "T9RP", 4) != 0, "invalid replay magic");
    const uint16_t version = (uint16_t)(bytes[4] | bytes[5] << 8);
    FAIL_IF(version != M_VERSION, "unsupported replay version 0x%x", version);
    FAIL_IF(bytes[6] != 0, "replay flag 6 is set");
    const uint32_t body_size = M_U32(bytes, 0xc);
    FAIL_IF(
        body_size < M_PLAIN_SIZE || body_size > size,
        "replay size does not match the file");
    uint8_t key = bytes[M_KEY_OFFSET];
    for (size_t i = M_CIPHER_START; i < body_size; i++) {
        bytes[i] = (uint8_t)(bytes[i] - key);
        key = (uint8_t)(key + 7);
    }
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = M_KEY_OFFSET; i < body_size; i++) {
        checksum += bytes[i];
    }
    FAIL_IF(checksum != M_U32(bytes, 0x10), "replay checksum does not match");
    return OK;
}

static RESULT M_ReadLayout(const uint8_t *const bytes, M_LAYOUT *const out)
{
    out->size = M_U32(bytes, 0xc);
    out->compressed_size = M_U32(bytes, 0x18);
    out->data_size = M_U32(bytes, 0x1c);
    size_t at = 0x20;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
            out->streams[side][i] = M_U32(bytes, at);
            at += 4;
        }
    }
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        out->fps[i] = M_U32(bytes, at);
        at += 4;
    }
    FAIL_IF(
        out->compressed_size != out->size - M_PLAIN_SIZE,
        "replay compressed size does not match the file");
    FAIL_IF(
        out->data_size < M_HEADER_SIZE - M_PLAIN_SIZE
            || out->data_size > M_MAX_DATA_SIZE,
        "replay data size is invalid");
    out->image_size = out->data_size + M_PLAIN_SIZE;
    return OK;
}

static RESULT M_Decompress(
    const uint8_t *const bytes, const M_LAYOUT *const layout,
    uint8_t *const out)
{
    memcpy(out, bytes, M_PLAIN_SIZE);
    READER packed;
    Reader_OpenBuffer(
        &packed, bytes + M_PLAIN_SIZE, layout->compressed_size, nullptr);
    size_t decoded = 0;
    const RESULT result = Lzss_Decode(
        &packed, out + M_PLAIN_SIZE, layout->data_size, &decoded, nullptr);
    Reader_Close(&packed);
    MUST(result, "replay data");
    FAIL_IF(decoded != layout->data_size, "replay data is truncated");
    return OK;
}

// Returns the offset of region, counted in the order that SaveReplay
// writes the regions: the streams of each side by round, then the frame
// rates by round. An absent region is 0.
static uint32_t M_RegionOffset(
    const M_LAYOUT *const layout, const int32_t region)
{
    if (region >= M_STREAM_REGION_COUNT) {
        return layout->fps[region - M_STREAM_REGION_COUNT];
    }
    const int32_t side = region / REPLAY_ROUND_COUNT;
    return layout->streams[side][region % REPLAY_ROUND_COUNT];
}

// Finds where region starts and ends: at the next present region in the
// order of SaveReplay, or at the end of the data. A region with no bytes
// starts where the next one does.
static RESULT M_FindRegion(
    const M_LAYOUT *const layout, const int32_t region, READER *const reader,
    READER *const out)
{
    const uint32_t start = M_RegionOffset(layout, region);
    uint32_t end = layout->image_size;
    for (int32_t next = region + 1; next < M_REGION_COUNT; next++) {
        if (M_RegionOffset(layout, next) != 0) {
            end = M_RegionOffset(layout, next);
            break;
        }
    }
    FAIL_IF(
        start < M_HEADER_SIZE || start > end || end > layout->image_size,
        "replay region %d is outside the data", region);
    Reader_Seek(reader, start);
    *out = Reader_Slice(reader, end - start);
    return OK;
}

static RESULT M_ReadStream(READER *const reader, REPLAY_STREAM *const stream)
{
    FAIL_IF(
        Reader_Remaining(reader) < M_STREAM_HEADER_SIZE,
        "replay stream is too short");
    FAIL_IF(
        (Reader_Remaining(reader) - M_STREAM_HEADER_SIZE) % M_FRAME_SIZE != 0,
        "replay stream has a partial frame");
    stream->score = Reader_ReadU32(reader);
    stream->rng_seed = Reader_ReadU16(reader);
    stream->character = Reader_ReadU8(reader);
    stream->cpu = Reader_ReadU8(reader);
    stream->lives = Reader_ReadU8(reader);
    stream->stage_choice = (int8_t)Reader_ReadU8(reader);
    stream->cpu_level = Reader_ReadU16(reader);
    stream->stage = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, stream->reserved_d, sizeof(stream->reserved_d));
    stream->extends_given = Reader_ReadI32(reader);
    Reader_ReadBytes(reader, stream->reserved_14, sizeof(stream->reserved_14));
    stream->frame_count = (int32_t)(Reader_Remaining(reader) / M_FRAME_SIZE);
    stream->frames =
        Mem_AllocArr((size_t)stream->frame_count, sizeof(REPLAY_FRAME));
    for (int32_t i = 0; i < stream->frame_count; i++) {
        stream->frames[i].buttons = Reader_ReadU16(reader);
    }
    return Reader_Result(reader);
}

static RESULT M_ReadRound(
    READER *const reader, const M_LAYOUT *const layout, const int32_t i,
    REPLAY_ROUND *const round)
{
    READER region;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        MUST(M_FindRegion(
            layout, side * REPLAY_ROUND_COUNT + i, reader, &region));
        MUST(
            M_ReadStream(&region, &round->streams[side]),
            "replay round %d stream %d", i, side);
    }
    MUST(M_FindRegion(layout, M_STREAM_REGION_COUNT + i, reader, &region));
    const size_t fps_count = Reader_Remaining(&region);
    round->fps = Reader_ReadAlloc(&region, fps_count, &g_HeapAllocator);
    round->fps_count = (int32_t)fps_count;
    for (int32_t side = SIDE_P1; side <= SIDE_P2; side++) {
        const uint8_t character = round->streams[side].character;
        FAIL_IF(
            character >= M_CHARACTER_COUNT,
            "invalid replay character %u in round %d", character, i);
    }
    return Reader_Result(&region);
}

static RESULT M_ReadName(READER *const reader, REPLAY_FILE *const file)
{
    char name_bytes[M_NAME_SIZE];
    Reader_ReadBytes(reader, name_bytes, sizeof(name_bytes));
    size_t name_size = 0;
    while (name_size < sizeof(name_bytes) && name_bytes[name_size] != '\0') {
        name_size++;
    }
    FAIL_IF(name_size == sizeof(name_bytes), "replay name is not terminated");
    char *name = nullptr;
    MUST(Cp932_Decode(name_bytes, name_size, &name), "replay name");
    const size_t size = strlen(name);
    if (size >= sizeof(file->name)) {
        Mem_Free(name);
        return FAIL("replay name is too long");
    }
    memcpy(file->name, name, size + 1);
    Mem_Free(name);
    return OK;
}

// Returns whether a round has any of its parts, and checks that it has
// all of them.
static RESULT M_HasRound(
    const M_LAYOUT *const layout, const int32_t i, bool *const present)
{
    int32_t parts = layout->fps[i] != 0 ? 1 : 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        parts += layout->streams[side][i] != 0 ? 1 : 0;
    }
    FAIL_IF(
        parts != 0 && parts != SIDE_COUNT + 1, "replay round %d is incomplete",
        i);
    *present = parts != 0;
    return OK;
}

static RESULT M_Read(
    READER *const reader, const M_LAYOUT *const layout, REPLAY_FILE *const file)
{
    Reader_Seek(reader, 7);
    file->saved = Reader_ReadU8(reader);
    Reader_ReadBytes(
        reader, file->unknown.after_flags, sizeof(file->unknown.after_flags));
    Reader_Seek(reader, M_FILL_OFFSET);
    file->random[2] = Reader_ReadU8(reader);
    file->random[0] = Reader_ReadU8(reader);
    Reader_ReadBytes(
        reader, file->unknown.after_key, sizeof(file->unknown.after_key));
    Reader_Seek(reader, M_PLAIN_SIZE);
    file->random[1] = Reader_ReadU8(reader);
    file->version_letter = (char)Reader_ReadU8(reader);
    file->sub_version = Reader_ReadU16(reader);
    Reader_ReadBytes(reader, file->date, sizeof(file->date));
    MUST(M_ReadName(reader, file));
    file->difficulty = Reader_ReadU8(reader);
    FAIL_IF(
        file->difficulty >= M_DIFFICULTY_COUNT, "invalid replay difficulty %u",
        file->difficulty);
    Reader_ReadBytes(
        reader, file->unknown.after_difficulty,
        sizeof(file->unknown.after_difficulty));
    Reader_ReadBytes(reader, &file->config, sizeof(file->config));
    Reader_ReadBytes(
        reader, file->unknown.after_config, sizeof(file->unknown.after_config));
    file->format_version = Reader_ReadU32(reader);
    file->exe_size = Reader_ReadU32(reader);
    file->exe_checksum = Reader_ReadU32(reader);
    Reader_ReadBytes(reader, file->exe_version, sizeof(file->exe_version));
    file->exe_version[sizeof(file->exe_version) - 1] = '\0';
    file->mode = Reader_ReadU8(reader);
    file->match = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, file->initial_lives, sizeof(file->initial_lives));
    Reader_ReadBytes(reader, file->variants, sizeof(file->variants));
    Reader_ReadBytes(
        reader, file->unknown.after_variants,
        sizeof(file->unknown.after_variants));
    MUST(Reader_Result(reader));
    bool any_round = false;
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        bool present = false;
        MUST(M_HasRound(layout, i, &present));
        if (present) {
            any_round = true;
            file->rounds[i] = Mem_AllocZ(sizeof(REPLAY_ROUND));
            MUST(M_ReadRound(reader, layout, i, file->rounds[i]));
        }
    }
    FAIL_IF(!any_round, "replay has no rounds");
    return OK;
}

static RESULT M_Decode(
    uint8_t *const bytes, const size_t size, const char *const name,
    REPLAY_FILE *const file)
{
    MUST(M_Decrypt(bytes, size));
    M_LAYOUT layout = {};
    MUST(M_ReadLayout(bytes, &layout));
    uint8_t *const data = Mem_Alloc(layout.image_size);
    RESULT result = M_Decompress(bytes, &layout, data);
    if (IS_OK(result)) {
        READER reader;
        Reader_OpenBuffer(&reader, data, layout.image_size, name);
        result = M_Read(&reader, &layout, file);
        Reader_Close(&reader);
    }
    Mem_Free(data);
    MUST(result);
    file->user_size = (int32_t)(size - layout.size);
    if (file->user_size > 0) {
        file->user = Mem_Alloc((size_t)file->user_size);
        memcpy(file->user, bytes + layout.size, (size_t)file->user_size);
    }
    return OK;
}

static void M_WriteStream(
    WRITER *const writer, const REPLAY_STREAM *const stream)
{
    Writer_WriteU32(writer, stream->score);
    Writer_WriteU16(writer, stream->rng_seed);
    Writer_WriteU8(writer, stream->character);
    Writer_WriteU8(writer, stream->cpu);
    Writer_WriteU8(writer, stream->lives);
    Writer_WriteU8(writer, (uint8_t)stream->stage_choice);
    Writer_WriteU16(writer, stream->cpu_level);
    Writer_WriteU8(writer, stream->stage);
    Writer_WriteBytes(writer, stream->reserved_d, sizeof(stream->reserved_d));
    Writer_WriteI32(writer, stream->extends_given);
    Writer_WriteBytes(writer, stream->reserved_14, sizeof(stream->reserved_14));
    for (int32_t i = 0; i < stream->frame_count; i++) {
        Writer_WriteU16(writer, stream->frames[i].buttons);
    }
}

// Encodes the name as SaveReplay stores it: over the first four bytes of
// "NO NAME", which stay past a shorter name's terminator.
static RESULT M_EncodeName(
    const REPLAY_FILE *const file, uint8_t out[M_NAME_SIZE])
{
    char *name = nullptr;
    MUST(Cp932_Encode(file->name, strlen(file->name), &name), "replay name");
    const size_t name_size = strlen(name);
    if (name_size >= M_NAME_SIZE) {
        Mem_Free(name);
        return FAIL("replay name exceeds eight CP932 bytes");
    }
    memset(out, 0, M_NAME_SIZE);
    memcpy(out, "NO N", 4);
    memcpy(out, name, name_size + 1);
    Mem_Free(name);
    return OK;
}

// Adds size bytes to *offset, at which a region starts, and reports
// failure when the offsets would leave their range.
static RESULT M_Place(
    size_t *const offset, const size_t size, uint32_t *const out)
{
    FAIL_IF(
        *offset > UINT32_MAX || size > UINT32_MAX - *offset,
        "replay exceeds its offset range");
    *out = (uint32_t)*offset;
    *offset += size;
    return OK;
}

// Writes the header and every present round's streams and frame rates,
// as SaveReplay lays out the data before it is compressed. Leaves the
// size, checksum and compressedSize fields zero, for M_Encode to fill
// once the data is compressed.
static RESULT M_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    const uint8_t *const random = file->random;
    M_LAYOUT layout = {};
    size_t offset = M_HEADER_SIZE;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
            if (file->rounds[i] == nullptr) {
                continue;
            }
            const int32_t count = file->rounds[i]->streams[side].frame_count;
            FAIL_IF(
                count < 0 || count > INT32_MAX / M_FRAME_SIZE,
                "replay frame count exceeds its size range");
            const size_t size =
                M_STREAM_HEADER_SIZE + (size_t)count * M_FRAME_SIZE;
            MUST(M_Place(&offset, size, &layout.streams[side][i]));
        }
    }
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        if (file->rounds[i] != nullptr) {
            const size_t size = (size_t)file->rounds[i]->fps_count;
            MUST(M_Place(&offset, size, &layout.fps[i]));
        }
    }
    FAIL_IF(
        offset - M_PLAIN_SIZE > M_MAX_DATA_SIZE,
        "replay data exceeds its size range");
    uint8_t name[M_NAME_SIZE];
    MUST(M_EncodeName(file, name));

    Writer_WriteBytes(writer, "T9RP", 4);
    Writer_WriteU16(writer, M_VERSION);
    Writer_WriteU8(writer, 0);
    Writer_WriteU8(writer, file->saved);
    Writer_WriteBytes(
        writer, file->unknown.after_flags, sizeof(file->unknown.after_flags));
    Writer_WriteU32(writer, 0);
    Writer_WriteU32(writer, 0);
    Writer_WriteU8(writer, random[2]);
    Writer_WriteU8(writer, random[0]);
    Writer_WriteBytes(
        writer, file->unknown.after_key, sizeof(file->unknown.after_key));
    Writer_WriteU32(writer, 0);
    Writer_WriteU32(writer, (uint32_t)(offset - M_PLAIN_SIZE));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
            Writer_WriteU32(writer, layout.streams[side][i]);
        }
    }
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        Writer_WriteU32(writer, layout.fps[i]);
    }
    Writer_WriteU8(writer, random[1]);
    Writer_WriteU8(writer, (uint8_t)file->version_letter);
    Writer_WriteU16(writer, file->sub_version);
    Writer_WriteBytes(writer, file->date, sizeof(file->date));
    Writer_WriteBytes(writer, name, sizeof(name));
    Writer_WriteU8(writer, file->difficulty);
    Writer_WriteBytes(
        writer, file->unknown.after_difficulty,
        sizeof(file->unknown.after_difficulty));
    Writer_WriteBytes(writer, &file->config, sizeof(file->config));
    Writer_WriteBytes(
        writer, file->unknown.after_config, sizeof(file->unknown.after_config));
    Writer_WriteU32(writer, file->format_version);
    Writer_WriteU32(writer, file->exe_size);
    Writer_WriteU32(writer, file->exe_checksum);
    Writer_WriteBytes(writer, file->exe_version, sizeof(file->exe_version));
    Writer_WriteU8(writer, file->mode);
    Writer_WriteU8(writer, file->match);
    Writer_WriteBytes(writer, file->initial_lives, sizeof(file->initial_lives));
    Writer_WriteBytes(writer, file->variants, sizeof(file->variants));
    Writer_WriteBytes(
        writer, file->unknown.after_variants,
        sizeof(file->unknown.after_variants));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
            if (file->rounds[i] != nullptr) {
                M_WriteStream(writer, &file->rounds[i]->streams[side]);
            }
        }
    }
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        const REPLAY_ROUND *const round = file->rounds[i];
        if (round != nullptr) {
            Writer_WriteBytes(writer, round->fps, (size_t)round->fps_count);
        }
    }
    return Writer_Result(writer);
}

// Compresses the data M_Write lays out, then seals it: fills the size,
// compressedSize and checksum fields and encrypts everything from
// compressedSize on, the inverse of M_Decrypt and M_Decompress. Appends
// the user section.
static RESULT M_Encode(const REPLAY_FILE *const file, WRITER *const out)
{
    WRITER plain;
    Writer_OpenBuffer(&plain, &g_HeapAllocator, nullptr);
    RESULT result = M_Write(&plain, file);
    if (!IS_OK(result)) {
        Result_Ignore(Writer_Close(&plain));
        return result;
    }
    size_t plain_size = Writer_Tell(&plain);
    WRITER packed;
    Writer_OpenBuffer(&packed, &g_HeapAllocator, nullptr);
    Lzss_Encode(plain.data + M_PLAIN_SIZE, plain_size - M_PLAIN_SIZE, &packed);
    size_t compressed_size = Writer_Tell(&packed);
    Writer_Seek(&plain, 0xc);
    Writer_WriteU32(&plain, (uint32_t)(compressed_size + M_PLAIN_SIZE));
    Writer_Seek(&plain, M_CIPHER_START);
    Writer_WriteU32(&plain, (uint32_t)compressed_size);
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = M_KEY_OFFSET; i < M_PLAIN_SIZE; i++) {
        checksum += plain.data[i];
    }
    for (size_t i = 0; i < compressed_size; i++) {
        checksum += packed.data[i];
    }
    Writer_Seek(&plain, 0x10);
    Writer_WriteU32(&plain, checksum);
    uint8_t *const header = Writer_TakeBuffer(&plain, &plain_size);
    Result_Ignore(Writer_Close(&plain));
    uint8_t *const body = Writer_TakeBuffer(&packed, &compressed_size);
    Result_Ignore(Writer_Close(&packed));
    uint8_t key = header[M_KEY_OFFSET];
    for (size_t i = M_CIPHER_START; i < M_PLAIN_SIZE; i++) {
        header[i] = (uint8_t)(header[i] + key);
        key = (uint8_t)(key + 7);
    }
    for (size_t i = 0; i < compressed_size; i++) {
        body[i] = (uint8_t)(body[i] + key);
        key = (uint8_t)(key + 7);
    }
    Writer_WriteBytes(out, header, M_PLAIN_SIZE);
    Writer_WriteBytes(out, body, compressed_size);
    if (file->user_size > 0) {
        Writer_WriteBytes(out, file->user, (size_t)file->user_size);
    }
    Mem_Free(header);
    Mem_Free(body);
    return Writer_Result(out);
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    return M_Encode(file, writer);
}

RESULT Replay_Load(READER *const reader, REPLAY_FILE **const out)
{
    *out = nullptr;
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size < M_PLAIN_SIZE, "replay header is too short");
    FAIL_IF(size > INT32_MAX, "replay exceeds its size range");
    uint8_t *const bytes = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    const RESULT result = M_Decode(bytes, size, Reader_GetName(reader), file);
    Mem_Free(bytes);
    if (!IS_OK(result)) {
        Replay_Free(file);
        return result;
    }
    *out = file;
    return OK;
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    memset(out, 0, sizeof(*out));
    out->difficulty = file->difficulty;
    out->mode = file->mode;
    out->match = file->match;
    memcpy(out->date, file->date, sizeof(out->date));
    memcpy(out->name, file->name, sizeof(out->name));
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        const REPLAY_ROUND *const round = file->rounds[i];
        if (round != nullptr) {
            out->rounds[i] = true;
            out->characters[i][0] = round->streams[SIDE_P1].character;
            out->characters[i][1] = round->streams[SIDE_P2].character;
        }
    }
}

void Replay_Free(REPLAY_FILE *const file)
{
    if (file == nullptr) {
        return;
    }
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        REPLAY_ROUND *const round = file->rounds[i];
        if (round != nullptr) {
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                Mem_Free(round->streams[side].frames);
            }
            Mem_Free(round->fps);
            Mem_Free(round);
        }
    }
    Mem_Free(file->user);
    Mem_Free(file);
}

#define M_RECORD_CHUNK_FRAMES 0xe0e
#define M_RECORD_PRIORITY 0x1a
#define M_LATCH_PRIORITY 7

typedef struct {
    REPLAY_FILE *file;
    REPLAY_ROUND *round;
    int32_t capacity;
    int32_t clear_frames;
    int32_t chunk_frames;
    int32_t chunk_fps;
    int32_t fps_base;
    bool records_frame;
    uint16_t words[SIDE_COUNT];
    CHAIN_ELEM calc;
    CHAIN_ELEM latch;
} M_RECORD;

static M_RECORD *m_Record;

static const char *const m_RecordCharacters[CHARACTER_COUNT] = {
    "霊夢",   "魔理沙",     "咲夜",     "妖夢",   "鈴仙", "チルノ",
    "リリカ", "ミスティア", "てゐ",     "幽香",   "文",   "メディスン",
    "小町",   "四季映姫",   "メルラン", "ルナサ",
};

static const char *const m_RecordModes[] = {
    "Story",          "Extra",          "Match 人 vs 人",
    "Match 人 vs 式", "Match 式 vs 人", "Match 式 vs 式",
};

static const char *const m_RecordDifficulties[DIFFICULTY_COUNT] = {
    "Easy", "Normal", "Hard", "Lunatic", "Extra",
};

static void M_FreeRound(REPLAY_ROUND *const round)
{
    if (round == nullptr) {
        return;
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
        Mem_Free(round->streams[side].frames);
    }
    Mem_Free(round->fps);
    Mem_Free(round);
}

static RESULT M_RecordAdded(M_RECORD *const record)
{
    const int32_t index = g_Session->story.round;
    FAIL_IF(
        index < 0 || index >= REPLAY_ROUND_COUNT, "recording has no round %d",
        index);
    if (record->file == nullptr) {
        REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
        record->file = file;
        file->difficulty = (uint8_t)g_Session->run.difficulty;
        file->mode = (uint8_t)g_Session->run.mode;
        file->match = g_Session->run.match == SESSION_MATCH_NETPLAY
            ? SESSION_MATCH_HUMAN_VS_HUMAN
            : (uint8_t)g_Session->run.match;
        file->exe_size = EXE_SIZE;
        file->exe_checksum = EXE_CHECKSUM;
        memcpy(file->exe_version, "0150a", 6);
        file->version_letter = 'a';
        file->sub_version = 0x150;
        file->format_version = 30;
        memcpy(file->name, "NO NAME", 8);
        for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
            file->initial_lives[side] = (uint8_t)g_Session->run.lives[side];
            file->variants[side] = (uint8_t)g_Session->run.variants[side];
            file->config.charges[side] = (uint8_t)g_Settings->charges[side];
        }
    }
    REPLAY_FILE *const file = record->file;
    M_FreeRound(file->rounds[index]);
    REPLAY_ROUND *const round = Mem_AllocZ(sizeof(REPLAY_ROUND));
    file->rounds[index] = round;
    record->round = round;
    record->capacity = 0;
    record->clear_frames = 0;
    record->chunk_frames = 0;
    record->chunk_fps = 0;
    record->fps_base = 0;
    for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
        REPLAY_STREAM *const stream = &round->streams[side];
        stream->rng_seed = g_Session->run.rng_seed;
        if (side == SIDE_SHARED) {
            continue;
        }
        stream->score = g_Session->sides[side].score.value;
        stream->character = (uint8_t)g_Session->run.characters[side];
        stream->cpu = g_Session->run.cpu[side];
        stream->lives = (uint8_t)g_Session->sides[side].lives;
        stream->cpu_level = (uint16_t)g_Session->story.cpu_levels[side];
    }
    round->streams[SIDE_P1].stage = (uint8_t)g_Session->match.stage;
    round->streams[SIDE_P1].stage_choice = (int8_t)g_Session->run.stage_choice;
    round->streams[SIDE_P1].extends_given = g_Session->sides[SIDE_P1].extends;
    return OK;
}

static CHAIN_STATUS M_LatchRecord(void *const arg)
{
    M_RECORD *const record = arg;
    record->records_frame = g_Session->run.playing && !g_Session->run.paused
        && !g_Session->run.out_of_lives;
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        record->words[side] = g_Buttons[side].word;
    }
    record->words[SIDE_SHARED] = g_SystemMatchButtons->word;
    Random_ResetGenerated();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Record(void *const arg)
{
    M_RECORD *const record = arg;
    if (!record->records_frame) {
        return CHAIN_CONTINUE;
    }
    if (g_Gui->round.state == GUI_ROUND_SCORED && !Gui_IsMsgRunning()
        && record->clear_frames++ >= 3) {
        return CHAIN_CONTINUE;
    }
    REPLAY_ROUND *const round = record->round;
    const int32_t frame = round->streams[SIDE_P1].frame_count;
    if (frame == record->capacity) {
        record->capacity += M_RECORD_CHUNK_FRAMES;
        for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
            round->streams[side].frames = Mem_ReallocArr(
                round->streams[side].frames, (size_t)record->capacity,
                sizeof(REPLAY_FRAME));
        }
        round->fps = Mem_Realloc(round->fps, (size_t)record->capacity / 30 + 4);
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
        REPLAY_STREAM *const stream = &round->streams[side];
        stream->frames[frame].buttons =
            side != SIDE_SHARED && stream->cpu != 0 ? 0 : record->words[side];
        stream->frame_count++;
    }
    if (frame % 30 == 0) {
        float rate = 60.0f;
        Host_GetTickRate(&rate);
        if (rate < 0.0f) {
            rate = 0.0f;
        } else if (rate > 127.0f) {
            rate = 127.0f;
        }
        const uint8_t fps = (uint8_t)(rate + 0.5f);
        round->fps[record->fps_base + record->chunk_fps++] = fps;
    }
    record->chunk_frames++;
    // SaveReplay drops the partial FPS sample of each 3598-frame chunk.
    round->fps_count = record->fps_base + record->chunk_frames / 30;
    if (record->chunk_frames == M_RECORD_CHUNK_FRAMES) {
        record->fps_base = round->fps_count;
        record->chunk_frames = 0;
        record->chunk_fps = 0;
    }
    return CHAIN_CONTINUE;
}

static void M_RecordDeleted(void *const arg)
{
    M_RECORD *const record = arg;
    Chain_Remove(&record->latch);
    Replay_Free(record->file);
    Mem_Free(record);
    m_Record = nullptr;
}

static RESULT M_RegisterRecord(void)
{
    if (m_Record != nullptr) {
        return M_RecordAdded(m_Record);
    }
    M_RECORD *const record = Mem_AllocZ(sizeof(M_RECORD));
    m_Record = record;
    const RESULT result = M_RecordAdded(record);
    if (!IS_OK(result)) {
        Replay_Free(record->file);
        Mem_Free(record);
        m_Record = nullptr;
        return result;
    }
    Chain_InitElem(&record->calc, M_Record, record);
    record->calc.deleted = M_RecordDeleted;
    MUST(Chain_AddCalc(&record->calc, M_RECORD_PRIORITY));
    Chain_InitElem(&record->latch, M_LatchRecord, record);
    MUST(Chain_AddCalc(&record->latch, M_LATCH_PRIORITY));
    M_LatchRecord(record);
    return OK;
}

static RESULT M_RecordUser(REPLAY_FILE *const file, const char *const name)
{
    const int32_t mode =
        file->mode == SESSION_MODE_MATCH ? file->match + 2 : file->mode;
    const int32_t p1 = g_Session->run.characters[SIDE_P1];
    const int32_t p2 = g_Session->run.characters[SIDE_P2];
    char *const characters = file->mode == SESSION_MODE_MATCH
        ? Str_Format(
              "対戦キャラ\t\t%s vs %s\r\n", m_RecordCharacters[p1],
              m_RecordCharacters[p2])
        : Str_Format("使用キャラ\t\t%s\r\n", m_RecordCharacters[p1]);
    char *const text = Str_Format(
        "プレイヤー名\t%s\r\nプレイ時刻\t%s\r\n難易度\t\t%s\r\nモード\t\t%"
        "s\r\n%s"
        "初期体力\t\t%1.1f vs %1.1f\r\nゲームのバージョン\t%s\r\n",
        name, Saves_GetDate(), m_RecordDifficulties[file->difficulty],
        m_RecordModes[mode], characters, (double)file->initial_lives[0] * 0.5,
        (double)file->initial_lives[1] * 0.5, "東方花映塚 ver 1.50a");
    Mem_Free(characters);
    char *encoded = nullptr;
    const RESULT result = Cp932_Encode(text, strlen(text), &encoded);
    Mem_Free(text);
    MUST(result);
    const size_t size = strlen(encoded) + 1;
    const size_t padded = (size + 1) & ~(size_t)1;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteU32(&writer, 0x52455355);
    Writer_WriteU32(&writer, (uint32_t)(padded + 12));
    Writer_WriteU32(&writer, 0);
    Writer_WriteBytes(&writer, encoded, size);
    if (padded != size) {
        Writer_WriteU8(&writer, 0);
    }
    Mem_Free(encoded);
    Mem_Free(file->user);
    size_t bytes;
    file->user = Writer_TakeBuffer(&writer, &bytes);
    file->user_size = (int32_t)bytes;
    return Writer_Close(&writer);
}

// Holds the playback session.
typedef struct {
    char *path;
    REPLAY_FILE *file;
    const REPLAY_ROUND *round;
    int32_t frame; // the calcs played of the round
    bool past_end_logged;
    CHAIN_ELEM calc;
    CHAIN_ELEM skip;
} M_REPLAY;

static M_REPLAY *m_Replay;

static RESULT M_LoadFile(M_REPLAY *const replay)
{
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(replay->path, &size);
    FAIL_IF(data == nullptr, "no replay is kept for %s", replay->path);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Replay_Load(&reader, &replay->file);
    Reader_Close(&reader);
    MUST(result, "%s", replay->path);
    return OK;
}

// Puts the round at the session's story round into the session, with the
// opponents of the story's earlier rounds as met, and the charge settings
// of the config that the replay recorded.
static RESULT M_PlayAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    replay->past_end_logged = false;
    replay->round = nullptr;
    if (replay->file == nullptr) {
        MUST(M_LoadFile(replay));
    }
    const REPLAY_FILE *const file = replay->file;
    const int32_t index = g_Session->story.round;
    FAIL_IF(
        index < 0 || index >= REPLAY_ROUND_COUNT
            || file->rounds[index] == nullptr,
        "replay has no round %d", index);
    const REPLAY_ROUND *const round = file->rounds[index];
    replay->round = round;
    SESSION session = *g_Session;
    memset(session.story.met, 0, sizeof(session.story.met));
    if (session.run.mode != SESSION_MODE_MATCH) {
        for (int32_t i = 0; i < index; i++) {
            const REPLAY_ROUND *const earlier = file->rounds[i];
            if (earlier != nullptr) {
                const uint8_t character = earlier->streams[SIDE_P2].character;
                if (character < CHARACTER_COUNT) {
                    session.story.met[character] = true;
                }
            }
        }
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const REPLAY_STREAM *const stream = &round->streams[side];
        session.run.characters[side] = stream->character;
        session.run.cpu[side] = stream->cpu != 0;
        session.story.cpu_levels[side] = stream->cpu_level;
        session.run.lives[side] = file->initial_lives[side];
        session.run.variants[side] = file->variants[side];
        session.sides[side].score.value = stream->score;
        session.sides[side].score.shown = stream->score;
        session.sides[side].lives = (float)stream->lives;
    }
    const REPLAY_STREAM *const p1 = &round->streams[SIDE_P1];
    session.match.stage = p1->stage;
    session.run.stage_choice = p1->stage_choice;
    session.run.difficulty = file->difficulty;
    session.sides[SIDE_P1].extends = p1->extends_given;
    Session_Restore(&session);
    // The original compares the byte to 1, so any other value moves slowly.
    int32_t charges[2] = {};
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const bool charge =
            file->config.charges[side] == SETTINGS_CHARGE_CHARGE;
        charges[side] = charge ? SETTINGS_CHARGE_CHARGE : SETTINGS_CHARGE_SLOW;
    }
    Session_SetCharges(charges);
    Random_RestoreSeed(p1->rng_seed);
    return OK;
}

// Returns the word of side's stream at the current frame. The original
// reads on into whatever follows the stream; this reads 0.
static uint16_t M_Word(M_REPLAY *const replay, const SIDE_ID side)
{
    const REPLAY_STREAM *const stream = &replay->round->streams[side];
    if (replay->frame < stream->frame_count) {
        return stream->frames[replay->frame].buttons;
    }
    if (!replay->past_end_logged) {
        LOG_WARNING("replay round has no more frames");
        replay->past_end_logged = true;
    }
    return 0;
}

// Plays the round's streams into the match's buttons: P1's, P2's and the
// system input's, which the dialogue reads.
static CHAIN_STATUS M_Play(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (replay->round == nullptr || !g_Session->run.playing) {
        return CHAIN_CONTINUE;
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
        Buttons_Play(side, M_Word(replay, side));
    }
    replay->frame++;
    return CHAIN_CONTINUE;
}

// Runs the calc chain again on two calcs of three while dialogue runs.
static CHAIN_STATUS M_Skip(void *const arg)
{
    const M_REPLAY *const replay = arg;
    if (g_Session->run.playing && Gui_IsMsgRunning()
        && replay->frame % M_SKIP_PERIOD != M_SKIP_PERIOD - 1) {
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    M_REPLAY *const replay = arg;
    Chain_Remove(&replay->skip);
    Buttons_SetPlaying(false);
    Replay_Free(replay->file);
    Mem_Free(replay->path);
    Mem_Free(replay);
    m_Replay = nullptr;
}

RESULT Replay_Register(const REPLAY_MODE mode, const char *const path)
{
    if (mode == REPLAY_RECORD) {
        FAIL_IF(m_Replay != nullptr, "playback is already running");
        return M_RegisterRecord();
    }
    FAIL_IF(mode != REPLAY_PLAY, "invalid replay mode %d", mode);
    FAIL_IF(m_Record != nullptr, "recording is already running");
    if (m_Replay != nullptr) {
        return M_PlayAdded(m_Replay);
    }
    FAIL_IF(path == nullptr, "replay path is missing");
    M_REPLAY *const replay = Mem_AllocZ(sizeof(M_REPLAY));
    m_Replay = replay;
    replay->path = Mem_Dup(path, strlen(path) + 1);
    Buttons_SetPlaying(true);
    Chain_InitElem(&replay->calc, M_Play, replay);
    replay->calc.added = M_PlayAdded;
    replay->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&replay->calc, M_PLAY_PRIORITY));
    Chain_InitElem(&replay->skip, M_Skip, replay);
    return Chain_AddCalc(&replay->skip, M_SKIP_PRIORITY);
}

void Replay_Discard(void)
{
    if (m_Record != nullptr) {
        Chain_Remove(&m_Record->calc);
    }
    if (m_Replay != nullptr) {
        Chain_Remove(&m_Replay->calc);
    }
}

RESULT Replay_Save(const char *const path, const char *const name)
{
    FAIL_IF(
        m_Record == nullptr || m_Record->file == nullptr, "no recorded run");
    FAIL_IF(
        path == nullptr || strncmp(path, "replay/", 7) != 0 || path[7] == 0
            || strchr(path + 7, '/') != nullptr || strchr(path, '\\') != nullptr
            || strstr(path, "..") != nullptr,
        "invalid replay path");
    FAIL_IF(name == nullptr, "replay name is missing");
    char *encoded = nullptr;
    MUST(Cp932_Encode(name, strlen(name), &encoded));
    const size_t length = strlen(encoded);
    Mem_Free(encoded);
    FAIL_IF(length > 8, "replay name exceeds eight CP932 bytes");
    REPLAY_FILE *const file = m_Record->file;
    MUST(M_RecordUser(file, name));
    file->saved = 1;
    snprintf(file->name, sizeof(file->name), "%s", name);
    snprintf(file->date, sizeof(file->date), "%s", Saves_GetDate());
    file->random[1] = (uint8_t)(Random_U16InRange(0x80) + 0x40);
    file->random[2] = (uint8_t)Random_U16InRange(0x100);
    file->random[0] = (uint8_t)Random_U16InRange(0x100);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT result = Replay_Write(&writer, file);
    if (!IS_OK(result)) {
        Result_Ignore(Writer_Close(&writer));
        return result;
    }
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    MUST(Writer_Close(&writer));
    Saves_PutReplayFile(path, data, size);
    return OK;
}
