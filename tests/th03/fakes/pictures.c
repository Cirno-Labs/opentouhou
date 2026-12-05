#include "tests/th03/fakes/pictures.h"

#include "tests/th03/fakes/fake.h"

#include <stdio.h>
#include <string.h>

FAKE_PICTURES fake_Pictures;

RESULT Pictures_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    Fake_Called("Pictures_Load");
    fake_Pictures.loads++;
    snprintf(fake_Pictures.path, FAKE_PATH_SIZE, "%s", path);
    memset(out, 0, sizeof(*out));
    out->width = fake_Pictures.width;
    out->height = fake_Pictures.height;
    return OK;
}

RESULT Pictures_LoadPalette(
    VFS *const files, const char *const path, GFX_COLOR out[16])
{
    Fake_Called("Pictures_LoadPalette");
    memset(out, 0, 16 * sizeof(out[0]));
    return OK;
}
