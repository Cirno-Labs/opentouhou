#include "tests/pbgz_builder.h"

#include "core/base/memory.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <string.h>

#define M_HEADER_SIZE 16

static const CRYPT_KEY m_HeaderKey = { 0x1b, 0x37, 12, 1024 };
static const CRYPT_KEY m_TableKey = { 0x3e, 0x9b, 128, 1024 };

// Writes size bytes of data to out, encrypted with key.
static void M_WriteEncrypted(
    WRITER *const out, const uint8_t *const data, const size_t size,
    const CRYPT_KEY *const key)
{
    uint8_t *const encrypted = Mem_Alloc(size);
    Crypt_Encrypt(data, size, key, encrypted);
    Writer_WriteBytes(out, encrypted, size);
    Mem_Free(encrypted);
}

uint8_t *PbgzBuilder_Build(
    const PBGZ_BUILDER_FILE *const files, const int32_t count,
    const int32_t count_bias, size_t *const size)
{
    WRITER table;
    Writer_OpenBuffer(&table, &g_HeapAllocator, nullptr);
    WRITER out;
    Writer_OpenBuffer(&out, &g_HeapAllocator, nullptr);
    static const uint8_t header[M_HEADER_SIZE] = { 0 };
    Writer_WriteBytes(&out, header, sizeof(header));
    for (int32_t i = 0; i < count; i++) {
        Writer_WriteBytes(&table, files[i].name, strlen(files[i].name) + 1);
        Writer_WriteU32(&table, (uint32_t)Writer_Tell(&out));
        Writer_WriteU32(&table, (uint32_t)files[i].size);
        Writer_WriteU32(&table, 0xdeadbeef);
        Lzss_Encode(files[i].data, files[i].size, &out);
    }
    size_t table_size;
    uint8_t *const table_bytes = Writer_TakeBuffer(&table, &table_size);
    Result_Ignore(Writer_Close(&table));

    const size_t table_offset = Writer_Tell(&out);
    WRITER packed;
    Writer_OpenBuffer(&packed, &g_HeapAllocator, nullptr);
    Lzss_Encode(table_bytes, table_size, &packed);
    Allocator_Free(&g_HeapAllocator, table_bytes, table_size);
    size_t packed_size;
    uint8_t *const packed_bytes = Writer_TakeBuffer(&packed, &packed_size);
    Result_Ignore(Writer_Close(&packed));
    M_WriteEncrypted(&out, packed_bytes, packed_size, &m_TableKey);
    Allocator_Free(&g_HeapAllocator, packed_bytes, packed_size);

    WRITER fields;
    Writer_OpenBuffer(&fields, &g_HeapAllocator, nullptr);
    Writer_WriteU32(&fields, (uint32_t)(count + count_bias) + 123456u);
    Writer_WriteU32(&fields, (uint32_t)table_offset + 345678u);
    Writer_WriteU32(&fields, (uint32_t)table_size + 567891u);
    size_t fields_size;
    uint8_t *const field_bytes = Writer_TakeBuffer(&fields, &fields_size);
    Result_Ignore(Writer_Close(&fields));
    Writer_Seek(&out, 0);
    Writer_WriteBytes(&out, "PBGZ", 4);
    M_WriteEncrypted(&out, field_bytes, fields_size, &m_HeaderKey);
    Allocator_Free(&g_HeapAllocator, field_bytes, fields_size);

    uint8_t *const bytes = Writer_TakeBuffer(&out, size);
    Result_Ignore(Writer_Close(&out));
    return bytes;
}
