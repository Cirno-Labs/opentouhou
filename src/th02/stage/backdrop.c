#include "th02/stage/backdrop.h"

#include "core/base/assert.h"

#include <string.h>

void StageBackdrop_Draw(const STAGE_BACKDROP *const backdrop)
{
    ASSERT(backdrop->image.pixels != nullptr && g_Grcg->mode == 0);
    Palette_Import(backdrop->image.palette);
    Palette_Show();
    Palette_Import(backdrop->image.palette);
    Palette_Show();
    Video_PutImage8(g_Clip, backdrop->image.pixels, 256, 80, 96, 144);
}
