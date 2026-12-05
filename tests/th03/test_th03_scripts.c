#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th03/assets/loaders/scripts.h"

TEST(formations_keep_order_and_owned_script_spans_after_reader_closes)
{
    uint8_t bytes[] = { 12, 0, 0, 0, 2, 0, 2, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0 };
    bytes[0] = sizeof(bytes) - 4;
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    FORMATIONS formations;
    CHECK(Result_Ignore(
        Scripts_LoadFormations(&reader, &allocator.allocator, &formations)));
    Reader_Close(&reader);
    memset(bytes, 255, sizeof(bytes));
    CHECK_EQ_INT(formations.count, 2);
    CHECK_EQ_INT(formations.items[0].count, 2);
    CHECK_EQ_INT(formations.items[0].scripts[0].size, 2);
    CHECK_EQ_INT(formations.items[0].scripts[0].data[0], 1);
    CHECK_EQ_INT(formations.items[0].scripts[1].data[0], 0);
    CHECK_EQ_INT(formations.items[1].count, 1);
    Scripts_FreeFormations(&formations, &allocator.allocator);
    Scripts_FreeFormations(&formations, &allocator.allocator);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    CHECK_EQ_INT(allocator.size_errors, 0);
}

TEST(malformed_formations_free_partial_storage_and_hide_all_spans)
{
    const uint8_t cases[][10] = {
        { 7, 0, 0, 0 },
        { 6, 0, 1, 0 },
        { 6, 0, 0, 0, 17, 0 },
        { 6, 0, 0, 0, 1, 0, 255 },
        { 6, 0, 0, 0, 1, 0, 3, 1, 2, 3 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        TEST_ALLOCATOR allocator;
        TestAllocator_Init(&allocator);
        READER reader;
        Reader_OpenBuffer(&reader, cases[i], sizeof(cases[i]), nullptr);
        FORMATIONS formations;
        CHECK(!Result_Ignore(Scripts_LoadFormations(
            &reader, &allocator.allocator, &formations)));
        CHECK(formations.storage == nullptr);
        CHECK_EQ_INT(formations.count, 0);
        CHECK_EQ_INT(allocator.live_blocks, 0);
        CHECK_EQ_INT(allocator.size_errors, 0);
        Reader_Close(&reader);
    }
}
