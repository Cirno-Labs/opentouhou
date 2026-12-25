#include "th05/assets/loaders/select.h"

#include "th05/display/video.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"

#include <string.h>

static const char *const m_Portraits[CHARACTER_COUNT] = {
    "op/sl00.cdg",
    "op/sl01.cdg",
    "op/sl02.cdg",
    "op/sl03.cdg",
};

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    const uint16_t width, const uint16_t height, const bool alpha,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = SpriteAssets_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    const bool layout =
        alpha ? out->layout == CDG_ALPHA_COLORS : out->layout != CDG_ALPHA;
    FAIL_IF(
        out->width != width || out->height != height || out->count < 1
            || !layout,
        "Invalid selection bank: %s", name);
    return OK;
}

RESULT SelectAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    SELECT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SELECT_ASSETS assets = {};
    MUST(Pi_LoadFile(files, "op/slb1.pi", allocator, &assets.background));
    TranslatorPi_Edits("op/slb1.pi", &assets.background);
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Selection background must be 640 by 400");
    for (size_t i = 0; i < CHARACTER_COUNT; i++) {
        MUST(M_LoadBank(
            files, m_Portraits[i], allocator, 224, 160, false,
            &assets.portraits[i]));
    }
    MUST(M_LoadBank(
        files, "op/sl04.cdg", allocator, 224, 160, false, &assets.locked));
    MUST(M_LoadBank(
        files, "op/slcl.cdg", allocator, 64, 16, true, &assets.cleared));
    const GFX_COLOR *const palette = assets.background.palette;
    for (size_t i = 0; i < CHARACTER_COUNT; i++) {
        SpriteAssets_PasteCdg(m_Portraits[i], &assets.portraits[i], palette);
    }
    SpriteAssets_PasteCdg("op/sl04.cdg", &assets.locked, palette);
    SpriteAssets_PasteCdg("op/slcl.cdg", &assets.cleared, palette);
    *out = assets;
    return OK;
}
