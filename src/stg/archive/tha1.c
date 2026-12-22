#include "stg/archive/tha1.h"

#include "core/archive/format.h"
#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <string.h>

#define M_MAGIC 0x31414854u
#define M_HEADER_SIZE 16
#define M_TABLE_SIZE_BIAS 123456789u
#define M_STORED_SIZE_BIAS 987654321u
#define M_ENTRY_COUNT_BIAS 135792468u
#define M_NAME_ALIGN 4

static const CRYPT_KEY m_HeaderKey = { 0x1b, 0x37, M_HEADER_SIZE, 16 };
// Covers the whole table, whatever its size.
static const CRYPT_KEY m_TableKey = { 0x3e, 0x9b, 128, INT32_MAX };

// Holds where the stored data of an entry lies and which key it takes.
typedef struct {
    uint32_t data_offset;
    uint32_t data_size;
    uint8_t key;
} M_RECORD;

typedef struct {
    char *name;
    uint32_t size;
    M_RECORD record;
} M_ENTRY;

typedef ARRAY(M_ENTRY) M_ENTRY_ARRAY;

// Returns the index of the key of the entry named by length bytes of name.
static uint8_t M_FindKey(const uint8_t *const name, const size_t length)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < length; i++) {
        sum = (uint8_t)(sum + name[i]);
    }
    return sum % THA1_KEY_COUNT;
}

static RESULT M_ReadName(
    READER *const table, char **const out, uint8_t *const key)
{
    const size_t start = Reader_Tell(table);
    const size_t remaining = Reader_Remaining(table);
    const uint8_t *const rest = Reader_Borrow(table, remaining);
    const uint8_t *const end =
        rest == nullptr ? nullptr : memchr(rest, 0, remaining);
    FAIL_IF(end == nullptr, "table runs past its unpacked size");
    const size_t length = (size_t)(end - rest);
    const size_t padded = (length + M_NAME_ALIGN) / M_NAME_ALIGN * M_NAME_ALIGN;
    Reader_Seek(table, start + padded);
    *key = M_FindKey(rest, length);
    return Cp932_Decode((const char *)rest, length, out);
}

static RESULT M_ReadEntries(
    READER *const table, const uint32_t entry_count,
    const uint32_t table_offset, M_ENTRY_ARRAY *const entries)
{
    for (uint32_t i = 0; i < entry_count; i++) {
        char *name;
        uint8_t key = 0;
        MUST(M_ReadName(table, &name, &key));
        uint32_t data_offset = 0;
        uint32_t size = 0;
        Reader_Read(table, &data_offset);
        Reader_Read(table, &size);
        // Skips a value that the original never reads.
        Reader_Skip(table, 4);
        if (Reader_Failed(table)) {
            Mem_Free(name);
            return FAIL("table runs past its unpacked size");
        }
        M_ENTRY *const entry = Array_AddOne(entries);
        entry->name = name;
        entry->size = size;
        entry->record = (M_RECORD) { .data_offset = data_offset, .key = key };
    }
    for (int32_t i = 0; i < entries->count; i++) {
        M_ENTRY *const entry = &entries->items[i];
        const uint32_t end = i + 1 < entries->count
            ? entries->items[i + 1].record.data_offset
            : table_offset;
        FAIL_IF(
            end < entry->record.data_offset,
            "%s: entry data ends before it starts", entry->name);
        entry->record.data_size = end - entry->record.data_offset;
        FAIL_IF(
            (uint64_t)entry->size > (uint64_t)entry->record.data_size
                    * LZSS_MAX_UNPACKED_PER_PACKED,
            "%s: entry is longer than its stored data can hold", entry->name);
    }
    return OK;
}

static RESULT M_AddEntries(
    READER *const table, const uint32_t entry_count,
    const uint32_t table_offset, ARCHIVE_TABLE *const out)
{
    M_ENTRY_ARRAY entries;
    Array_Create(&entries, &g_HeapAllocator);
    const RESULT result =
        M_ReadEntries(table, entry_count, table_offset, &entries);
    for (int32_t i = 0; i < entries.count; i++) {
        const M_ENTRY *const entry = &entries.items[i];
        if (IS_OK(result)) {
            ArchiveTable_Add(
                out, entry->name, entry->size, 0, &entry->record,
                sizeof(entry->record));
        }
        Mem_Free(entry->name);
    }
    Array_Free(&entries);
    return result;
}

// Returns the size bytes at offset of archive, which Mem_Free releases, or
// nullptr when they run past its end.
static uint8_t *M_ReadStored(
    READER *const archive, const uint32_t offset, const uint32_t size)
{
    Reader_Seek(archive, offset);
    uint8_t *const stored = Mem_Alloc(size);
    Reader_ReadBytes(archive, stored, size);
    if (Reader_Failed(archive)) {
        Mem_Free(stored);
        return nullptr;
    }
    return stored;
}

// Unpacks the stored bytes of encrypted, decrypted with key, into out,
// which holds exactly size bytes.
static RESULT M_Unpack(
    const uint8_t *const encrypted, const size_t stored_size,
    const CRYPT_KEY *const key, uint8_t *const out, const size_t size)
{
    uint8_t *const packed = Mem_Alloc(stored_size);
    Crypt_Decrypt(encrypted, stored_size, key, packed);
    READER reader;
    Reader_OpenBuffer(&reader, packed, stored_size, nullptr);
    size_t decoded = 0;
    const bool fits =
        Result_Ignore(Lzss_Decode(&reader, out, size, &decoded, nullptr));
    Mem_Free(packed);
    FAIL_IF(!fits, "data is longer than recorded");
    FAIL_IF(decoded != size, "data is shorter than recorded");
    return OK;
}

RESULT Tha1_ReadTable(READER *const archive, ARCHIVE_TABLE *const table)
{
    uint8_t encrypted[M_HEADER_SIZE];
    Reader_ReadBytes(archive, encrypted, sizeof(encrypted));
    FAIL_IF(Reader_Failed(archive), "header runs past the end");
    uint8_t header[M_HEADER_SIZE];
    Crypt_Decrypt(encrypted, sizeof(encrypted), &m_HeaderKey, header);
    READER fields;
    Reader_OpenBuffer(&fields, header, sizeof(header), nullptr);
    const uint32_t magic = Reader_ReadU32(&fields);
    const uint32_t table_size = Reader_ReadU32(&fields) - M_TABLE_SIZE_BIAS;
    const uint32_t stored_size = Reader_ReadU32(&fields) - M_STORED_SIZE_BIAS;
    const uint32_t entry_count = Reader_ReadU32(&fields) - M_ENTRY_COUNT_BIAS;
    FAIL_IF(magic != M_MAGIC, "bad magic");
    // The original reads the count as signed.
    FAIL_IF((int32_t)entry_count <= 0, "archive has no entries");
    const size_t archive_size = Reader_Size(archive);
    FAIL_IF(
        stored_size > archive_size - M_HEADER_SIZE,
        "table runs past the start of the archive");
    FAIL_IF(
        table_size > (uint64_t)stored_size * LZSS_MAX_UNPACKED_PER_PACKED,
        "table is longer than its stored data can hold");
    const uint32_t table_offset = (uint32_t)(archive_size - stored_size);

    uint8_t *const stored = M_ReadStored(archive, table_offset, stored_size);
    uint8_t *const unpacked = Mem_Alloc(table_size);
    RESULT result = stored == nullptr
        ? FAIL("runs past the end")
        : M_Unpack(stored, stored_size, &m_TableKey, unpacked, table_size);
    if (IS_OK(result)) {
        READER reader;
        Reader_OpenBuffer(&reader, unpacked, table_size, nullptr);
        result = M_AddEntries(&reader, entry_count, table_offset, table);
    } else {
        result = Result_Prefix(result, "table");
    }
    Mem_Free(stored);
    Mem_Free(unpacked);
    return result;
}

RESULT Tha1_ReadEntry(
    READER *const archive, const void *const keys, const void *const data,
    uint8_t *const out, const size_t size)
{
    const M_RECORD *const record = data;
    const CRYPT_KEY *const key = &((const THA1_KEYS *)keys)->keys[record->key];
    uint8_t *const stored =
        M_ReadStored(archive, record->data_offset, record->data_size);
    FAIL_IF(stored == nullptr, "data runs past the end");
    RESULT result = OK;
    if (record->data_size == size) {
        Crypt_Decrypt(stored, size, key, out);
    } else {
        result = M_Unpack(stored, record->data_size, key, out, size);
    }
    Mem_Free(stored);
    return result;
}
