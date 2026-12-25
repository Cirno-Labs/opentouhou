#include "th05/assets/loaders/staff_roll.h"

#include <stdio.h>
#include <string.h>

static RESULT M_LoadPatterns(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t tiny_count, BFNT_PATTERN_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result =
        Bfnt_LoadPatterns(&reader, allocator, 0, tiny_count, out);
    Reader_Close(&reader);
    return result;
}

RESULT StaffRollAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t i = 0; i < STAFF_ROLL_PICTURES; i++) {
        char path[32];
        snprintf(path, sizeof(path), "op/STF%02zu.CDG", i);
        READER reader;
        MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
        const RESULT result =
            SpriteAssets_LoadCdg(&reader, allocator, &out->pictures[i]);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(out->pictures[i].count == 0, "%s has no image", path);
    }
    const uint16_t tiny_count = STAFF_ROLL_PARTICLE_CELS + 2;
    MUST(M_LoadPatterns(
        files, "op/STF01.BFT", allocator, tiny_count, &out->particles));
    FAIL_IF(
        out->particles.width != 8 || out->particles.height != 8
            || out->particles.count < tiny_count,
        "STF01.BFT must hold eight 8 by 8 cels");
    READER reader;
    MUST(Vfs_Open(files, "op/STF00.BFT", VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, &out->orb);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->orb.width != 32 || out->orb.height != 32
            || out->orb.count < STAFF_ROLL_ORB_CELS
            || out->orb.bits_per_pixel != 4,
        "STF00.BFT must hold four 32 by 32 cels");
    const GFX_COLOR *const palette =
        out->orb.has_palette ? out->orb.palette : out->particles.palette;
    for (size_t i = 0; i < STAFF_ROLL_PICTURES; i++) {
        char path[32];
        snprintf(path, sizeof(path), "op/STF%02zu.CDG", i);
        SpriteAssets_PasteCdg(path, &out->pictures[i], palette);
    }
    return OK;
}
