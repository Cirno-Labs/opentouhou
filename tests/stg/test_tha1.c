#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/tha1_builder.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "stg/archive/tha1.h"
#include "stg/crypt.h"

#include <string.h>

#define M_HEADER_SIZE 16

static const CRYPT_KEY m_HeaderKey = { 0x1b, 0x37, M_HEADER_SIZE, 16 };

static const THA1_KEYS m_Keys = {
    .keys = {
        { 0x1b, 0x37, 0x40, 0x2800 },
        { 0x51, 0xe9, 0x40, 0x3000 },
        { 0xc1, 0x51, 0x80, 0x3200 },
        { 0x03, 0x19, 0x400, 0x7800 },
        { 0xab, 0xcd, 0x200, 0x2800 },
        { 0x12, 0x34, 0x80, 0x3200 },
        { 0x35, 0x97, 0x80, 0x2800 },
        { 0x99, 0x37, 0x400, 0x2000 },
    },
};

typedef struct {
    uint8_t *bytes;
    size_t size;
} M_ARCHIVE;

static M_ARCHIVE M_Build(
    const THA1_BUILDER_FILE *const files, const int32_t count)
{
    M_ARCHIVE archive;
    archive.bytes = Tha1Builder_Build(files, count, &m_Keys, &archive.size);
    return archive;
}

static void M_Free(const M_ARCHIVE *const archive)
{
    Allocator_Free(&g_HeapAllocator, archive->bytes, archive->size);
}

// Replaces the header field at offset, counted in the decrypted header.
static void M_SetHeaderField(
    const M_ARCHIVE *const archive, const size_t offset, const uint32_t value)
{
    uint8_t header[M_HEADER_SIZE];
    Crypt_Decrypt(archive->bytes, sizeof(header), &m_HeaderKey, header);
    memcpy(header + offset, &value, sizeof(value));
    Crypt_Encrypt(header, sizeof(header), &m_HeaderKey, archive->bytes);
}

static RESULT M_Open(
    const M_ARCHIVE *const bytes, const ARCHIVE_FORMAT *const format,
    const ALLOCATOR *const allocator, ARCHIVE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes->bytes, bytes->size, "test.dat");
    return Archive_Open(format, &reader, allocator, out);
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
    static const ARCHIVE_FORMAT format = THA1_FORMAT(&m_Keys);
    const char *const a = "hello, hello, hello world";
    const char *const raw = "stored as it is";
    const char *const c = "the last entry ends at the table";
    const THA1_BUILDER_FILE files[] = {
        { "a.txt", (const uint8_t *)a, strlen(a), false },
        { "raw.txt", (const uint8_t *)raw, strlen(raw), true },
        { "b.txt", (const uint8_t *)"", 0, false },
        { "C.txt", (const uint8_t *)c, strlen(c), false },
    };
    const M_ARCHIVE bytes = M_Build(files, 4);

    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    ARCHIVE *archive;
    CHECK(Result_Log(
        M_Open(&bytes, &format, &test.allocator, &archive), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Archive_GetCount(archive), 4);
    CHECK(M_ReadsAs(archive, &test.allocator, "a.txt", files[0].data, 25));
    CHECK(M_ReadsAs(archive, &test.allocator, "raw.txt", files[1].data, 15));
    CHECK(M_ReadsAs(archive, &test.allocator, "b.txt", files[2].data, 0));
    CHECK(M_ReadsAs(archive, &test.allocator, "c.TXT", files[3].data, 32));
    Archive_Close(archive);
    CHECK_EQ_INT(test.live_blocks, 0);
    M_Free(&bytes);
}

// Pads each name with 1 to 4 zeros, to a multiple of 4 bytes.
TEST(names_of_every_length_read_back)
{
    static const ARCHIVE_FORMAT format = THA1_FORMAT(&m_Keys);
    const uint8_t data[] = { 1, 2, 3 };
    const THA1_BUILDER_FILE files[] = {
        { "abc", data, 1, false },
        { "abcd", data, 2, false },
        { "abcde", data, 3, false },
        { "abcdefgh", data, 3, true },
    };
    const M_ARCHIVE bytes = M_Build(files, 4);
    ARCHIVE *archive;
    CHECK(Result_Log(
        M_Open(&bytes, &format, &g_HeapAllocator, &archive), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(archive, &g_HeapAllocator, "abc", data, 1));
    CHECK(M_ReadsAs(archive, &g_HeapAllocator, "abcd", data, 2));
    CHECK(M_ReadsAs(archive, &g_HeapAllocator, "abcde", data, 3));
    CHECK(M_ReadsAs(archive, &g_HeapAllocator, "abcdefgh", data, 3));
    Archive_Close(archive);
    M_Free(&bytes);
}

// The bytes of "a.txt" sum to 495, which picks key 7 of 8.
TEST(an_entry_takes_the_key_of_its_name_sum)
{
    uint8_t plain[3000];
    for (size_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t)(i * 7);
    }
    const THA1_BUILDER_FILE files[] = {
        { "a.txt", plain, sizeof(plain), true },
    };
    const M_ARCHIVE bytes = M_Build(files, 1);

    THA1_KEYS other_key = m_Keys;
    other_key.keys[6].key ^= 0xff;
    const ARCHIVE_FORMAT other_format = THA1_FORMAT(&other_key);
    ARCHIVE *archive;
    CHECK(Result_Log(
        M_Open(&bytes, &other_format, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(archive, &g_HeapAllocator, "a.txt", plain, sizeof(plain)));
    Archive_Close(archive);

    THA1_KEYS its_key = m_Keys;
    its_key.keys[7].key ^= 0xff;
    const ARCHIVE_FORMAT its_format = THA1_FORMAT(&its_key);
    CHECK(Result_Log(
        M_Open(&bytes, &its_format, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(!M_ReadsAs(archive, &g_HeapAllocator, "a.txt", plain, sizeof(plain)));
    Archive_Close(archive);
    M_Free(&bytes);
}

TEST(a_bad_magic_fails)
{
    static const ARCHIVE_FORMAT format = THA1_FORMAT(&m_Keys);
    const THA1_BUILDER_FILE files[] = {
        { "a", (const uint8_t *)"a", 1, false },
    };
    const M_ARCHIVE bytes = M_Build(files, 1);
    M_SetHeaderField(&bytes, 0, 0x32414854u);
    ARCHIVE *archive;
    const RESULT result = M_Open(&bytes, &format, &g_HeapAllocator, &archive);
    CHECK_EQ_STR(result.message, "test.dat: bad magic");
    Result_Ignore(result);
    M_Free(&bytes);
}

TEST(no_entries_fail)
{
    static const ARCHIVE_FORMAT format = THA1_FORMAT(&m_Keys);
    const THA1_BUILDER_FILE files[] = {
        { "a", (const uint8_t *)"a", 1, false },
    };
    const M_ARCHIVE bytes = M_Build(files, 1);
    M_SetHeaderField(&bytes, 12, 135792468u);
    ARCHIVE *archive;
    const RESULT result = M_Open(&bytes, &format, &g_HeapAllocator, &archive);
    CHECK_EQ_STR(result.message, "test.dat: archive has no entries");
    Result_Ignore(result);
    M_Free(&bytes);
}

TEST(a_table_larger_than_the_archive_fails)
{
    static const ARCHIVE_FORMAT format = THA1_FORMAT(&m_Keys);
    const THA1_BUILDER_FILE files[] = {
        { "a", (const uint8_t *)"a", 1, false },
    };
    const M_ARCHIVE bytes = M_Build(files, 1);
    M_SetHeaderField(&bytes, 8, (uint32_t)bytes.size + 987654321u);
    ARCHIVE *archive;
    const RESULT result = M_Open(&bytes, &format, &g_HeapAllocator, &archive);
    CHECK_EQ_STR(
        result.message, "test.dat: table runs past the start of the archive");
    Result_Ignore(result);
    M_Free(&bytes);
}
