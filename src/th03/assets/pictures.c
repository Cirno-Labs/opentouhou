#include "th03/assets/pictures.h"

RESULT Pictures_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    return OK;
}
