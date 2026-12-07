#include "th04/assets/loaders/staff_roll.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"

#include <stdio.h>
#include <string.h>

static RESULT M_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    STAFF_ROLL_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t i = 0; i < 2; i++) {
        char path[32];
        snprintf(path, sizeof(path), "op/SFF%zu.PI", i + 1);
        MUST(Pictures_Load(files, path, allocator, &data->backgrounds[i]));
        FAIL_IF(
            data->backgrounds[i].width != VIDEO_WIDTH
                || data->backgrounds[i].height != VIDEO_HEIGHT,
            "Staff background must be 640 by 400: %s", path);
    }
    for (size_t i = 0; i < 9; i++) {
        for (size_t member = 0; member < 2; member++) {
            char path[32];
            snprintf(
                path, sizeof(path), "op/SFF%zu%s.CDG", i + 1,
                member != 0 ? "B" : "");
            READER reader;
            MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
            SPRITE_BANK *const bank = &data->sprites[i][member];
            const RESULT result = Sprites_LoadCdg(&reader, allocator, bank);
            Reader_Close(&reader);
            MUST(result);
            FAIL_IF(
                bank->count != 1 || bank->width > VIDEO_WIDTH
                    || bank->height > VIDEO_HEIGHT
                    || (member == 0 && bank->layout != CDG_ALPHA_COLORS)
                    || bank->layout == CDG_ALPHA,
                "Invalid staff sprite: %s", path);
        }
    }
    return OK;
}

RESULT StaffRollAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, allocator, out);
    if (!IS_OK(result)) {
        StaffRollAssets_Free(out, allocator);
    }
    return result;
}

void StaffRollAssets_Free(
    STAFF_ROLL_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    STAFF_ROLL_DATA *const data = (STAFF_ROLL_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t i = 0; i < 2; i++) {
            Pictures_Free(&data->backgrounds[i], allocator);
        }
        for (size_t i = 0; i < 9; i++) {
            for (size_t member = 0; member < 2; member++) {
                Sprites_Free(&data->sprites[i][member], allocator);
            }
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}
