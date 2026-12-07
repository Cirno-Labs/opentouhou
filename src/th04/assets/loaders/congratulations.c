#include "th04/assets/loaders/congratulations.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"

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
            MUST(Pictures_Load(files, path, allocator, picture));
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
    const RESULT result = M_Load(files, allocator, out);
    if (!IS_OK(result)) {
        CongratulationsAssets_Free(out, allocator);
    }
    return result;
}

void CongratulationsAssets_Free(
    CONGRATULATIONS_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    CONGRATULATIONS_DATA *const data = (CONGRATULATIONS_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            for (size_t rank = 0; rank < 5; rank++) {
                Pictures_Free(&data->pictures[character][rank], allocator);
            }
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}
