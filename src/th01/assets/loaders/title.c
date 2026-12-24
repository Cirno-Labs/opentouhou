#include "th01/assets/loaders/title.h"

#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/pictures.h"
#include "th01/display/video.h"

static RESULT M_LoadImage(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, name, VFS_IN_MEMORY, allocator, out));
    const bool full = out->width == VIDEO_WIDTH && out->height == VIDEO_HEIGHT;
    FAIL_IF(!full, "%s must be a 640 by 400 image", name);
    return OK;
}

RESULT TitleAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    *out = (TITLE_ASSETS) {};
    MUST(M_LoadImage(files, "REIIDEN2.grp", allocator, &out->title));
    MUST(M_LoadImage(files, "REIIDEN3.grp", allocator, &out->revealed));
    MUST(M_LoadImage(files, "op_win.grp", allocator, &out->window));
    // The code points of the main menu and its prompt.
    return FontAssets_LoadGameText(
        font, " 　ＡＣＥＨＩＫＮＯＰＱＲＳＴＵＹ", allocator, &out->font);
}
