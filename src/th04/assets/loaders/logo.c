#include "th04/assets/loaders/logo.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

static const char *const m_FireworkNames[] = {
    "op/zun02.bft",
    "op/zun04.bft",
    "op/zun01.bft",
    "op/zun03.bft",
};

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(out->bits_per_pixel != 4, "Logo fireworks require four-bit colors");
    return OK;
}

RESULT LogoAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator, LOGO_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    LOGO_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/zun00.pi", allocator, &assets.picture));
    FAIL_IF(
        assets.picture.width != VIDEO_WIDTH
            || assets.picture.height != VIDEO_HEIGHT,
        "Logo background must be 640 by 400");
    int32_t count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_FireworkNames); i++) {
        MUST(M_LoadBank(
            files, m_FireworkNames[i], allocator, &assets.fireworks[i]));
        count += assets.fireworks[i].count;
    }
    FAIL_IF(count < 20, "Logo fireworks require twenty patterns");
    *out = assets;
    return OK;
}
