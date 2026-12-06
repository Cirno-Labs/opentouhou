#include "th01/assets/loaders/title.h"

#include "th01/assets/loaders/fonts.h"
#include "th01/display/video.h"

static RESULT M_LoadImage(
    VFS *const vfs, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(vfs, name, VFS_IN_MEMORY, &reader));
    RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    if (IS_OK(result)
        && (out->width != VIDEO_WIDTH || out->height != VIDEO_HEIGHT)) {
        result = FAIL("%s must be a 640 by 400 image", name);
    }
    return result;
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
