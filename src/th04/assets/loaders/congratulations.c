#include "th04/assets/loaders/congratulations.h"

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
    CONGRATULATIONS_ASSETS *const out)
{
    CONGRATULATIONS_DATA *const data =
        Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t rank = 0; rank < 5; rank++) {
            char path[32];
            snprintf(path, sizeof(path), "op/CONG%zu%zu.PI", character, rank);
            PI_IMAGE *const picture = &data->pictures[character][rank];
            MUST(Pi_LoadFile(files, path, allocator, picture));
            TranslatorPi_Edits(path, picture);
            FAIL_IF(
                picture->width != VIDEO_WIDTH
                    || picture->height != VIDEO_HEIGHT,
                "Congratulations picture must be 640 by 400: %s", path);
        }
    }
    return OK;
}

RESULT CongratulationsAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    CONGRATULATIONS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return M_Load(files, allocator, out);
}
