#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/pbgz.h"

#include <string.h>

#define M_HEADER_SIZE 16

static const CRYPT_KEY m_HeaderKey = { 0x1b, 0x37, 12, 1024 };
static const CRYPT_KEY m_TableKey = { 0x3e, 0x9b, 128, 1024 };
static const CRYPT_KEY m_MusicKey = { 0x1b, 0x37, 64, 10240 };

typedef struct {
    const char *name;
    const uint8_t *data;
    size_t size;
} M_FILE;

typedef struct {
    uint8_t *bytes;
    size_t size;
} M_ARCHIVE;

static uint8_t *M_Encrypt(
    const uint8_t *const data, const size_t size, const CRYPT_KEY *const key)
{
    uint8_t *const out = Mem_Alloc(size);
    Crypt_Encrypt(data, size, key, out);
    return out;
}

// Builds a PBGZ archive of count files: the magic, the encrypted header,
// each file LZSS-packed, then the LZSS-packed, encrypted table. count_bias
// is added to the recorded entry count.
static M_ARCHIVE M_Build(
    const M_FILE *const files, const int32_t count, const int32_t count_bias)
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
    uint8_t *const encrypted =
        M_Encrypt(packed_bytes, packed_size, &m_TableKey);
    Writer_WriteBytes(&out, encrypted, packed_size);
    Mem_Free(encrypted);
    Allocator_Free(&g_HeapAllocator, packed_bytes, packed_size);

    WRITER fields;
    Writer_OpenBuffer(&fields, &g_HeapAllocator, nullptr);
    Writer_WriteU32(&fields, (uint32_t)(count + count_bias) + 123456u);
    Writer_WriteU32(&fields, (uint32_t)table_offset + 345678u);
    Writer_WriteU32(&fields, (uint32_t)table_size + 567891u);
    size_t fields_size;
    uint8_t *const field_bytes = Writer_TakeBuffer(&fields, &fields_size);
    Result_Ignore(Writer_Close(&fields));
    uint8_t *const encrypted_fields =
        M_Encrypt(field_bytes, fields_size, &m_HeaderKey);
    Writer_Seek(&out, 0);
    Writer_WriteBytes(&out, "PBGZ", 4);
    Writer_WriteBytes(&out, encrypted_fields, fields_size);
    Mem_Free(encrypted_fields);
    Allocator_Free(&g_HeapAllocator, field_bytes, fields_size);

    M_ARCHIVE archive;
    archive.bytes = Writer_TakeBuffer(&out, &archive.size);
    Result_Ignore(Writer_Close(&out));
    return archive;
}

static void M_Free(const M_ARCHIVE *const archive)
{
    Allocator_Free(&g_HeapAllocator, archive->bytes, archive->size);
}

static RESULT M_Open(
    const M_ARCHIVE *const bytes, const ALLOCATOR *const allocator,
    ARCHIVE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes->bytes, bytes->size, "test.dat");
    return Archive_Open(&g_PbgzFormat, &reader, allocator, out);
}

static bool M_ReadsAs(
    ARCHIVE *const archive, const ALLOCATOR *const allocator,
    const char *const path, const uint8_t *const expected, const size_t size)
{
    const ARCHIVE_ENTRY *const entry = Archive_Find(archive, path);
    if (entry == nullptr || ArchiveEntry_GetSize(entry) != size) {
        return false;
    }
    uint8_t *data;
    if (!Result_Log(Archive_Read(archive, entry, &data), LOG_LEVEL_ERROR)) {
        return false;
    }
    const bool same = memcmp(data, expected, size) == 0;
    Allocator_Free(allocator, data, size);
    return same;
}

TEST(entries_read_back)
{
    const char *const a = "hello, hello, hello world";
    const char *const c = "the last entry ends at the table";
    const M_FILE files[] = {
        { "a.txt", (const uint8_t *)a, strlen(a) },
        { "b.txt", (const uint8_t *)"", 0 },
        { "C.txt", (const uint8_t *)c, strlen(c) },
    };
    const M_ARCHIVE bytes = M_Build(files, 3, 0);

    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    ARCHIVE *archive;
    CHECK(
        Result_Log(M_Open(&bytes, &test.allocator, &archive), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Archive_GetCount(archive), 3);
    CHECK(M_ReadsAs(archive, &test.allocator, "data/a.txt", files[0].data, 25));
    CHECK(M_ReadsAs(archive, &test.allocator, "b.txt", files[1].data, 0));
    CHECK(M_ReadsAs(archive, &test.allocator, "c.TXT", files[2].data, 32));
    Archive_Close(archive);
    CHECK_EQ_INT(test.live_blocks, 0);
    M_Free(&bytes);
}

TEST(an_encrypted_entry_reads_decrypted_and_padded)
{
    uint8_t plain[300];
    for (size_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t)(i * 13);
    }
    uint8_t file[sizeof(plain) + 4] = { 'e', 'd', 'z', 'M' };
    Crypt_Encrypt(plain, sizeof(plain), &m_MusicKey, file + 4);
    const M_FILE files[] = { { "bgm.fmt", file, sizeof(file) } };
    const M_ARCHIVE bytes = M_Build(files, 1, 0);

    uint8_t expected[sizeof(file)] = { 0 };
    memcpy(expected, plain, sizeof(plain));
    ARCHIVE *archive;
    CHECK(Result_Log(
        M_Open(&bytes, &g_HeapAllocator, &archive), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(
        archive, &g_HeapAllocator, "bgm.fmt", expected, sizeof(expected)));
    Archive_Close(archive);
    M_Free(&bytes);
}

TEST(an_unknown_kind_reads_as_it_is)
{
    const uint8_t file[] = { 'e', 'd', 'z', 'Q', 1, 2, 3, 4, 5, 6 };
    const M_FILE files[] = { { "x.dat", file, sizeof(file) } };
    const M_ARCHIVE bytes = M_Build(files, 1, 0);
    ARCHIVE *archive;
    CHECK(Result_Log(
        M_Open(&bytes, &g_HeapAllocator, &archive), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(archive, &g_HeapAllocator, "x.dat", file, sizeof(file)));
    Archive_Close(archive);
    M_Free(&bytes);
}

TEST(a_bad_magic_fails)
{
    const M_FILE files[] = { { "a", (const uint8_t *)"a", 1 } };
    const M_ARCHIVE bytes = M_Build(files, 1, 0);
    bytes.bytes[3] = '4';
    ARCHIVE *archive;
    const RESULT result = M_Open(&bytes, &g_HeapAllocator, &archive);
    CHECK_EQ_STR(result.message, "test.dat: bad magic");
    Result_Ignore(result);
    M_Free(&bytes);
}

TEST(no_entries_fail)
{
    const M_FILE files[] = { { "a", (const uint8_t *)"a", 1 } };
    const M_ARCHIVE bytes = M_Build(files, 1, -1);
    ARCHIVE *archive;
    const RESULT result = M_Open(&bytes, &g_HeapAllocator, &archive);
    CHECK_EQ_STR(result.message, "test.dat: archive has no entries");
    Result_Ignore(result);
    M_Free(&bytes);
}
