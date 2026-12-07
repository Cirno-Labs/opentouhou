#include "th02/assets/loaders/title.h"

#include "th02/assets/loaders/sprite_assets.h"

#include "core/base/utils.h"

#include <string.h>

static const char *const m_TitleFlashImages[] = {
    "opa.pi",
    "opb.pi",
    "opc.pi",
};

static RESULT M_LoadScreen(
    VFS *const files, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(
        files, "op2.pi", allocator, &assets->menu_background));
    MUST(Pictures_LoadPicture(files, "op.pi", allocator, &assets->background));
    for (size_t i = 0; i < ARRAY_SIZE(m_TitleFlashImages); i++) {
        PICTURE image;
        MUST(Pictures_LoadPicture(
            files, m_TitleFlashImages[i], allocator, &image));
        assets->flash[i] = image.view;
    }

    uint8_t colors[16][3];
    for (size_t i = 0; i < 16; i++) {
        const GFX_COLOR color = assets->background.palette[i];
        colors[i][0] = color.red;
        colors[i][1] = color.green;
        colors[i][2] = color.blue;
    }
    READER rgb;
    MUST(Vfs_Open(files, "op.rgb", VFS_STREAM, &rgb));
    const RESULT result = Pictures_LoadPalette(&rgb, colors);
    Reader_Close(&rgb);
    MUST(result);
    for (size_t i = 0; i < 16; i++) {
        assets->menu_palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    return OK;
}

static RESULT M_LoadAll(
    VFS *const files, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    MUST(SpriteAssets_LoadGaiji(files, VFS_STREAM, assets->gaiji));
    MUST(M_LoadScreen(files, allocator, assets));
    return OK;
}

RESULT TitleAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    memset(assets, 0, sizeof(*assets));
    TITLE_ASSETS staged;
    memset(&staged, 0, sizeof(staged));
    MUST(M_LoadAll(files, allocator, &staged));
    *assets = staged;
    assets->glyphs = g_TextGaiji;
    return OK;
}
