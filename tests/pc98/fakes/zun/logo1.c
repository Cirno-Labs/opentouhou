#include "pc98/zun/logo1.h"

#include <string.h>

// A fake pc98/zun/logo1.c for program tests: the logo loads as an empty
// sprite sheet and ends at once.

void ZunLogo1_Init(ZUN_LOGO1 *const logo, uint8_t *const pages[2])
{
    memset(logo, 0, sizeof(*logo));
}

bool ZunLogo1_Tick(
    ZUN_LOGO1 *const logo, uint8_t *const pages[2],
    const uint8_t *const sprites)
{
    return false;
}

void ZunLogo1_Palette(
    const ZUN_LOGO1 *const logo, const GFX_COLOR source[16], GFX_COLOR out[16])
{
    memcpy(out, source, sizeof(GFX_COLOR[16]));
}

RESULT ZunLogo1_Load(
    VFS *const files, const ALLOCATOR *const allocator, BFNT *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}
