#include "th03/assets/loaders/gameplay.h"

#include "th03/assets/loaders/pictures.h"

#include <stdio.h>
#include <string.h>

static const char *const m_ResultLabels[9] = {
    "ＭＡＸ　Ｃｏｍｂｏ　　　×",        "ゲージアタック回数　　　×",
    "ボスアタック回数　　　　×",        "ボスリバーサル回数　　　×",
    "ボスパニック回数　　　　×",        "　　　ＴＯＴＡＬ　　　　　",
    "　　ＷＩＮＮＥＲ　ＢＯＮＵＳ　　", "　　　ＡＬＬ　ＣＬＥＡＲ！！　　",
    "残り人数　　　　　　　　×",
};

static RESULT M_Bank(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, const int32_t count,
    const uint8_t bits, BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count != count
            || out->bits_per_pixel != bits,
        "Invalid battle pattern geometry: %s", path);
    return OK;
}

static RESULT M_Portrait(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadMrs(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_Picture(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, path, allocator, out));
    FAIL_IF(
        out->width != width || out->height != height,
        "Invalid battle picture geometry: %s", path);
    return OK;
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Picture(files, "EN2.PI", allocator, 640, 48, &out->frame));
    for (size_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02u16.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 320, 16, &out->shots[i][0]));
        snprintf(path, sizeof(path), "%02uEX.PI", (unsigned)i);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        MUST(M_Picture(files, path, allocator, 320, height, &out->shots[i][1]));
    }
    for (uint8_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02uCH.BF2", i);
        MUST(M_Bank(files, path, allocator, 32, 32, 9, 4, &out->players[i]));
        snprintf(path, sizeof(path), "%02uBM.MRS", i);
        MUST(M_Portrait(files, path, allocator, &out->bombs[i]));
        snprintf(path, sizeof(path), "%02uEX.MRS", i);
        MUST(M_Portrait(files, path, allocator, &out->portraits[i]));
    }
    MUST(M_Bank(files, "LOSE.BF2", allocator, 64, 32, 4, 4, &out->loss));
    MUST(M_Bank(files, "ROUND.BF2", allocator, 32, 16, 22, 4, &out->round));
    MUST(M_Bank(files, "ZIKICW.BF2", allocator, 32, 16, 16, 4, &out->rings));
    BFNT gaiji;
    MUST(M_Bank(files, "GAMEFT.BFT", allocator, 16, 16, 256, 1, &gaiji));
    MUST(Fonts_LoadGaiji(&gaiji, out->gaiji));
    for (uint8_t i = 0; i < 9; i++) {
        MUST(Fonts_LoadText(
            font, m_ResultLabels[i], allocator, &out->results[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "ENEDAT.DAT", VFS_STREAM, &reader));
    const RESULT result =
        Scripts_LoadFormations(&reader, allocator, &out->formations);
    Reader_Close(&reader);
    return result;
}
