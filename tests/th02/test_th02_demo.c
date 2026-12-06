#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th02/th02_session.h"
#include "th02/assets/loaders/data.h"
#include "th02/session.h"

#include "core/base/memory.h"

#include <string.h>

// Writes the three demo files, each size bytes long, and mounts them.
static VFS *M_Files(const char *const name, const size_t size)
{
    uint8_t bytes[DEMO_INPUT_COUNT * 2] = {};
    bytes[0] = 0x34;
    bytes[1] = 0x12;
    bytes[sizeof(bytes) - 1] = 0x80;
    char *const directory = TestDir_Prepare(name);
    static const char *const paths[] = {
        "demo1.rec",
        "demo2.rec",
        "demo3.rec",
    };
    for (size_t i = 0; i < 3; i++) {
        char *const path = TestDir_Join(directory, paths[i]);
        bytes[2] = (uint8_t)i;
        TestDir_Write(path, bytes, size);
        Mem_Free(path);
    }
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, true)));
    Mem_Free(directory);
    return files;
}

TEST(recording_is_owned_and_requires_exact_word_count)
{
    DEMO_RECORD records[3];
    VFS *files = M_Files("demo-whole", DEMO_INPUT_COUNT * 2);
    CHECK(Result_Ignore(Data_LoadDemos(files, records)));
    Vfs_Destroy(files);
    for (size_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(records[i].keys[0], 0x1234);
        CHECK_EQ_INT(records[i].keys[1], i);
        CHECK_EQ_INT(records[i].keys[DEMO_INPUT_COUNT - 1], 0x8000);
    }
    files = M_Files("demo-short", DEMO_INPUT_COUNT * 2 - 1);
    CHECK(!Result_Ignore(Data_LoadDemos(files, records)));
    Vfs_Destroy(files);
    for (size_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(records[i].keys[0], 0);
        CHECK_EQ_INT(records[i].keys[DEMO_INPUT_COUNT - 1], 0);
    }
}

TEST(demo_session_selects_the_original_stage_shot_and_seed_frame)
{
    for (int i = 1; i <= 3; i++) {
        TestSession_Set((SESSION) {
            .demo_num = i,
            .difficulty = 1,
            .score = 987,
            .start_lives = 2,
        });
        Session_ConfigureDemo();
        CHECK_EQ_INT(g_Session->stage, 4 - i);
        CHECK_EQ_INT(g_Session->shot_type, i == 1 ? 0 : i == 2 ? 2 : 1);
        CHECK_EQ_INT(g_Session->frame, 18);
        CHECK_EQ_INT(g_Session->score, 987);
        CHECK_EQ_INT(g_Session->start_lives, 2);
    }
}
