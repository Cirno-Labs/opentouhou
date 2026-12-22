#include "tests/tha1_builder.h"

#include "core/base/memory.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <string.h>

#define M_HEADER_SIZE 16

static const CRYPT_KEY m_HeaderKey = { 0x1b, 0x37, M_HEADER_SIZE, 16 };
static const CRYPT_KEY m_TableKey = { 0x3e, 0x9b, 128, INT32_MAX };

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

// Writes the LZSS-packed size bytes of data to out, encrypted with key.
static void M_WritePacked(
    WRITER *const out, const uint8_t *const data, const size_t size,
    const CRYPT_KEY *const key)
{
    WRITER packed;
    Writer_OpenBuffer(&packed, &g_HeapAllocator, nullptr);
    Lzss_Encode(data, size, &packed);
    size_t packed_size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&packed, &packed_size);
    Result_Ignore(Writer_Close(&packed));
    M_WriteEncrypted(out, bytes, packed_size, key);
    Allocator_Free(&g_HeapAllocator, bytes, packed_size);
}

static uint8_t M_FindKey(const char *const name)
{
    uint8_t sum = 0;
    for (const char *c = name; *c != '\0'; c++) {
        sum = (uint8_t)(sum + (uint8_t)*c);
    }
    return sum % THA1_KEY_COUNT;
}

uint8_t *Tha1Builder_Build(
    const THA1_BUILDER_FILE *const files, const int32_t count,
    const THA1_KEYS *const keys, size_t *const size)
{
    WRITER table;
    Writer_OpenBuffer(&table, &g_HeapAllocator, nullptr);
    WRITER out;
    Writer_OpenBuffer(&out, &g_HeapAllocator, nullptr);
    static const uint8_t header[M_HEADER_SIZE] = { 0 };
    Writer_WriteBytes(&out, header, sizeof(header));
    for (int32_t i = 0; i < count; i++) {
        const THA1_BUILDER_FILE *const file = &files[i];
        const size_t length = strlen(file->name);
        static const uint8_t padding[4] = { 0 };
        Writer_WriteBytes(&table, file->name, length);
        Writer_WriteBytes(&table, padding, 4 - length % 4);
        Writer_WriteU32(&table, (uint32_t)Writer_Tell(&out));
        Writer_WriteU32(&table, (uint32_t)file->size);
        Writer_WriteU32(&table, 0);
        const CRYPT_KEY *const key = &keys->keys[M_FindKey(file->name)];
        if (file->raw) {
            M_WriteEncrypted(&out, file->data, file->size, key);
        } else {
            M_WritePacked(&out, file->data, file->size, key);
        }
    }
    size_t table_size = 0;
    uint8_t *const table_bytes = Writer_TakeBuffer(&table, &table_size);
    Result_Ignore(Writer_Close(&table));
    const size_t table_offset = Writer_Tell(&out);
    M_WritePacked(&out, table_bytes, table_size, &m_TableKey);
    Allocator_Free(&g_HeapAllocator, table_bytes, table_size);
    const size_t stored_size = Writer_Tell(&out) - table_offset;

    WRITER fields;
    Writer_OpenBuffer(&fields, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&fields, "THA1", 4);
    Writer_WriteU32(&fields, (uint32_t)table_size + 123456789u);
    Writer_WriteU32(&fields, (uint32_t)stored_size + 987654321u);
    Writer_WriteU32(&fields, (uint32_t)count + 135792468u);
    size_t fields_size = 0;
    uint8_t *const field_bytes = Writer_TakeBuffer(&fields, &fields_size);
    Result_Ignore(Writer_Close(&fields));
    Writer_Seek(&out, 0);
    M_WriteEncrypted(&out, field_bytes, fields_size, &m_HeaderKey);
    Allocator_Free(&g_HeapAllocator, field_bytes, fields_size);

    uint8_t *const bytes = Writer_TakeBuffer(&out, size);
    Result_Ignore(Writer_Close(&out));
    return bytes;
}
