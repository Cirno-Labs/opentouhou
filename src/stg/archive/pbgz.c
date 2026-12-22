#include "stg/archive/pbgz.h"

#include "core/archive/format.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/archive/pbg4.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <string.h>

#define M_MAGIC 0x5a474250u
#define M_HEADER_SIZE 12
#define M_ENTRY_COUNT_BIAS 123456u
#define M_TABLE_OFFSET_BIAS 345678u
#define M_TABLE_SIZE_BIAS 567891u
#define M_FILE_HEADER_SIZE 4

static const CRYPT_KEY m_HeaderKey = { 0x1b, 0x37, M_HEADER_SIZE, 1024 };
static const CRYPT_KEY m_TableKey = { 0x3e, 0x9b, 128, 1024 };

static RESULT M_UnpackTable(
    READER *const archive, const uint32_t table_offset,
    const uint32_t table_size, uint8_t *const out)
{
    Reader_Seek(archive, table_offset);
    const size_t packed_size = Reader_Remaining(archive);
    uint8_t *const encrypted = Mem_Alloc(packed_size);
    uint8_t *const packed = Mem_Alloc(packed_size);
    Reader_ReadBytes(archive, encrypted, packed_size);
    Crypt_Decrypt(encrypted, packed_size, &m_TableKey, packed);
    READER reader;
    Reader_OpenBuffer(&reader, packed, packed_size, nullptr);
    size_t decoded = 0;
    const bool fits =
        Result_Ignore(Lzss_Decode(&reader, out, table_size, &decoded, nullptr));
    Mem_Free(packed);
    Mem_Free(encrypted);
    FAIL_IF(Reader_Failed(archive), "table runs past the end");
    FAIL_IF(!fits, "table is longer than recorded");
    FAIL_IF(decoded != table_size, "table is shorter than recorded");
    return OK;
}

// Returns the key of the file kind that data starts with, or nullptr when
// data is not encrypted.
static const CRYPT_KEY *M_FindFileKey(
    const PBGZ_FILE_KEYS *const keys, const uint8_t *const data,
    const size_t size)
{
    if (size <= M_FILE_HEADER_SIZE || memcmp(data, "edz", 3) != 0) {
        return nullptr;
    }
    for (size_t i = 0; i < ARRAY_SIZE(keys->kinds); i++) {
        if (data[3] == (uint8_t)keys->kinds[i].letter) {
            return &keys->kinds[i].key;
        }
    }
    return nullptr;
}

RESULT Pbgz_ReadTable(READER *const archive, ARCHIVE_TABLE *const table)
{
    uint32_t magic = 0;
    Reader_Read(archive, &magic);
    FAIL_IF(magic != M_MAGIC || Reader_Failed(archive), "bad magic");
    uint8_t encrypted[M_HEADER_SIZE];
    Reader_ReadBytes(archive, encrypted, sizeof(encrypted));
    FAIL_IF(Reader_Failed(archive), "header runs past the end");
    uint8_t header[M_HEADER_SIZE];
    Crypt_Decrypt(encrypted, sizeof(encrypted), &m_HeaderKey, header);
    READER fields;
    Reader_OpenBuffer(&fields, header, sizeof(header), nullptr);
    const uint32_t entry_count = Reader_ReadU32(&fields) - M_ENTRY_COUNT_BIAS;
    const uint32_t table_offset = Reader_ReadU32(&fields) - M_TABLE_OFFSET_BIAS;
    const uint32_t table_size = Reader_ReadU32(&fields) - M_TABLE_SIZE_BIAS;
    // The original reads the count as signed.
    FAIL_IF((int32_t)entry_count <= 0, "archive has no entries");
    FAIL_IF(
        table_offset >= Reader_Size(archive),
        "table runs past the end of the archive");
    const uint64_t packed_size = Reader_Size(archive) - table_offset;
    FAIL_IF(
        table_size > packed_size * LZSS_MAX_UNPACKED_PER_PACKED,
        "table is longer than its packed data can hold");

    uint8_t *const unpacked = Mem_Alloc(table_size);
    RESULT result = M_UnpackTable(archive, table_offset, table_size, unpacked);
    if (IS_OK(result)) {
        READER reader;
        Reader_OpenBuffer(&reader, unpacked, table_size, nullptr);
        result = Pbg4_AddEntries(&reader, entry_count, table_offset, table);
    }
    Mem_Free(unpacked);
    return result;
}

RESULT Pbgz_ReadEntry(
    READER *const archive, const void *const keys, const void *const data,
    uint8_t *const out, const size_t size)
{
    MUST(Pbg4_ReadEntry(archive, data, out, size));
    const CRYPT_KEY *const key = M_FindFileKey(keys, out, size);
    if (key != nullptr) {
        const size_t body_size = size - M_FILE_HEADER_SIZE;
        uint8_t *const body = Mem_Alloc(body_size);
        memcpy(body, out + M_FILE_HEADER_SIZE, body_size);
        Crypt_Decrypt(body, body_size, key, out);
        memset(out + body_size, 0, M_FILE_HEADER_SIZE);
        Mem_Free(body);
    }
    return OK;
}
