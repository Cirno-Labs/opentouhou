#include "tests/test_image_edit.h"

#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/writer.h"
#include "core/vfs/mount.h"

VFS *TestImageEdit_Begin(
    const char *const name, const char *const path, const IMAGE *const image)
{
    char *const directory = TestDir_Prepare(name);
    if (image != nullptr) {
        char *const file = Str_Format("%s.png", path);
        char *const image_path = TestDir_Join(directory, file);
        WRITER writer;
        CHECK(
            Result_Log(Writer_OpenFile(&writer, image_path), LOG_LEVEL_ERROR));
        Image_EncodePng(image, &writer);
        CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
        Mem_Free(image_path);
        Mem_Free(file);
    }
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Log(
        Vfs_MountDir(files, "images", directory, 0, false), LOG_LEVEL_ERROR));
    Mem_Free(directory);
    return files;
}

void TestImageEdit_End(VFS *const files)
{
    Vfs_Destroy(files);
}
