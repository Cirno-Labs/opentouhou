#include "th01/assets/loaders/title.h"

#include "th01/assets/loaders/fonts.h"
#include "th01/assets/loaders/pictures.h"
#include "th01/display/video.h"

static RESULT M_LoadImage(
    VFS *const vfs, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    MUST(Pictures_Load(vfs, name, VFS_IN_MEMORY, allocator, out));
    const bool full = out->width == VIDEO_WIDTH && out->height == VIDEO_HEIGHT;
    FAIL_IF(!full, "%s must be a 640 by 400 image", name);
    return OK;
}

RESULT TitleAssets_Load(
    VFS *const vfs, const FONT_ROM *const rom, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const out)
{
    *out = (TITLE_ASSETS) {};
    MUST(M_LoadImage(vfs, "REIIDEN2.grp", allocator, &out->title));
    MUST(M_LoadImage(vfs, "REIIDEN3.grp", allocator, &out->revealed));
    MUST(M_LoadImage(vfs, "op_win.grp", allocator, &out->window));
    // The code points of the main menu and its prompt.
    return Fonts_LoadText(
        rom, " 　ＡＣＥＨＩＫＮＯＰＱＲＳＴＵＹ", allocator, &out->font);
}
