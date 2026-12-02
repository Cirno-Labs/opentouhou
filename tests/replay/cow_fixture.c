#include "tests/hdi_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"

TEST(build_copy_on_write_fixture)
{
    static const HDI_BUILDER_ENTRY entries[] = {
        { "KEEP.TXT", "unchanged", 9, false },
        { "WRITE.TXT", "before", 6, false },
    };
    char *const directory = TestDir_Prepare("image");
    char *const path = TestDir_Join(directory, "base.hdi");
    const HDI_BUILDER_IMAGE image = HdiBuilder_Build(512, true, entries, 2);
    TestDir_Write(path, image.data, image.size);
    Mem_Free(image.data);
    Mem_Free(path);
    Mem_Free(directory);
}
