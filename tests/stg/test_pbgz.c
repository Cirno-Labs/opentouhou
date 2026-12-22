#include "tests/pbgz_builder.h"
#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "stg/archive/pbgz.h"
#include "stg/crypt.h"

#include <string.h>

static const CRYPT_KEY m_MusicKey = { 0x1b, 0x37, 64, 10240 };
static const CRYPT_KEY m_WaveKey = { 0x12, 0x34, 1024, 1024 };

static const PBGZ_FILE_KEYS m_FileKeys = {
    .kinds = {
        { 'M', { 0x1b, 0x37, 64, 10240 } },
        { 'T', { 0x51, 0xe9, 64, 12288 } },
        { 'A', { 0xc1, 0x51, 1024, 1024 } },
        { 'J', { 0x03, 0x19, 1024, 1024 } },
        { 'E', { 0xab, 0xcd, 512, 4096 } },
        { 'W', { 0x12, 0x34, 1024, 1024 } },
        { '-', { 0x35, 0x97, 128, 10240 } },
        { '*', { 0x99, 0x37, 1024, 4096 } },
    },
};

static const ARCHIVE_FORMAT m_Format = PBGZ_FORMAT(&m_FileKeys);

typedef struct {
    uint8_t *bytes;
    size_t size;
} M_ARCHIVE;

static M_ARCHIVE M_Build(
    const PBGZ_BUILDER_FILE *const files, const int32_t count,
    const int32_t count_bias)
{
    M_ARCHIVE archive;
    archive.bytes = PbgzBuilder_Build(files, count, count_bias, &archive.size);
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
    return Archive_Open(&m_Format, &reader, allocator, out);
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
    const PBGZ_BUILDER_FILE files[] = {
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
    const PBGZ_BUILDER_FILE files[] = { { "bgm.fmt", file, sizeof(file) } };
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

TEST(an_entry_takes_the_key_of_its_letter)
{
    uint8_t plain[3000];
    for (size_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t)(i * 7);
    }
    uint8_t file[sizeof(plain) + 4] = { 'e', 'd', 'z', 'W' };
    Crypt_Encrypt(plain, sizeof(plain), &m_WaveKey, file + 4);
    const PBGZ_BUILDER_FILE files[] = { { "se.wav", file, sizeof(file) } };
    const M_ARCHIVE bytes = M_Build(files, 1, 0);

    uint8_t expected[sizeof(file)] = { 0 };
    memcpy(expected, plain, sizeof(plain));
    ARCHIVE *archive;
    CHECK(Result_Log(
        M_Open(&bytes, &g_HeapAllocator, &archive), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(
        archive, &g_HeapAllocator, "se.wav", expected, sizeof(expected)));
    Archive_Close(archive);
    M_Free(&bytes);
}

TEST(an_unknown_kind_reads_as_it_is)
{
    const uint8_t file[] = { 'e', 'd', 'z', 'Q', 1, 2, 3, 4, 5, 6 };
    const PBGZ_BUILDER_FILE files[] = { { "x.dat", file, sizeof(file) } };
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
    const PBGZ_BUILDER_FILE files[] = { { "a", (const uint8_t *)"a", 1 } };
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
    const PBGZ_BUILDER_FILE files[] = { { "a", (const uint8_t *)"a", 1 } };
    const M_ARCHIVE bytes = M_Build(files, 1, -1);
    ARCHIVE *archive;
    const RESULT result = M_Open(&bytes, &g_HeapAllocator, &archive);
    CHECK_EQ_STR(result.message, "test.dat: archive has no entries");
    Result_Ignore(result);
    M_Free(&bytes);
}
