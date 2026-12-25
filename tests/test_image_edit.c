#include "tests/test_image_edit.h"

#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/writer.h"
#include "core/vfs/mount.h"

#include <string.h>

TEST_IMAGE_EDIT TestImageEdit_Begin(
    const char *const name, const char *const translation,
    const IMAGE *const image)
{
    char *const directory = TestDir_Prepare(name);
    char *const text_path = TestDir_Join(directory, TRANSLATION_PATH);
    TestDir_Write(text_path, translation, strlen(translation));
    Mem_Free(text_path);
    if (image != nullptr) {
        char *const image_path = TestDir_Join(directory, "image.png");
        WRITER writer;
        CHECK(
            Result_Log(Writer_OpenFile(&writer, image_path), LOG_LEVEL_ERROR));
        Image_EncodePng(image, &writer);
        CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
        Mem_Free(image_path);
    }
    TEST_IMAGE_EDIT edit = { .files = Vfs_Create(&g_HeapAllocator) };
    CHECK(Result_Log(
        Vfs_MountDir(edit.files, "", directory, 0, false), LOG_LEVEL_ERROR));
    Mem_Free(directory);
    CHECK(Result_Log(
        Translation_Load(
            edit.files, TRANSLATION_PATH, &g_HeapAllocator, &edit.translation),
        LOG_LEVEL_ERROR));
    return edit;
}

void TestImageEdit_End(TEST_IMAGE_EDIT *const edit)
{
    Translation_Free(edit->translation);
    Vfs_Destroy(edit->files);
    memset(edit, 0, sizeof(*edit));
}
