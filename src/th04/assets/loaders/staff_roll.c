#include "th04/assets/loaders/staff_roll.h"

#include "th04/assets/loaders/sprite_assets.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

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
        MUST(Pi_LoadFile(files, path, allocator, &data->backgrounds[i]));
        TranslatorPi_Edits(path, &data->backgrounds[i]);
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
            const RESULT result =
                SpriteAssets_LoadCdg(&reader, allocator, bank);
            Reader_Close(&reader);
            MUST(result);
            FAIL_IF(
                bank->count != 1 || bank->width > VIDEO_WIDTH
                    || bank->height > VIDEO_HEIGHT
                    || (member == 0 && bank->layout != CDG_ALPHA_COLORS)
                    || bank->layout == CDG_ALPHA,
                "Invalid staff sprite: %s", path);
            const PI_IMAGE *const background =
                &data->backgrounds[i < 3 ? 0 : 1];
            SpriteAssets_PasteCdg(path, bank, background->palette);
        }
    }
    return OK;
}

RESULT StaffRollAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return M_Load(files, allocator, out);
}
